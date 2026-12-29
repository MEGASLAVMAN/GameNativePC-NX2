/* GameNativePC NX2: tela de escolha do jogo, antes de o motor iniciar.
 * sdmc:/GameNativePC-NX2/wine/games.txt, uma linha por jogo: Nome|programa|capa|env (capa e env opcionais).
 * A capa e RGBA cru de 300x450. Autor: MEGASLAVMAN. */
#include <dirent.h>
#include <strings.h>
#define MENU_MAX 32
#define COVER_W 300
#define COVER_H 450
#ifndef MENU_PREV_LOG
#define MENU_PREV_LOG "sdmc:/GameNativePC-NX2/wine.prev.log"
#endif
/* capas JPG/PNG (stb_image, dominio publico) */
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#define STBI_NO_THREAD_LOCALS
#define STBI_NO_FAILURE_STRINGS
#include "stb_image.h"

/* capa automatica: procura pelo nome do jogo na loja Steam e depois no catalogo da GOG
 * (paginas publicas, sem login), por HTTPS com o certificado conferido (cacert.pem). */
#include <sys/socket.h>
#include <netdb.h>
#include <unistd.h>
#include <ctype.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>
#include <mbedtls/version.h>
#if MBEDTLS_VERSION_MAJOR >= 3
#include <psa/crypto.h>
#endif

static int net_random( void *ctx, unsigned char *out, size_t len ) { randomGet( out, len ); return 0; }

#define NET_MAX (4 * 1024 * 1024)

static mbedtls_x509_crt net_ca;
static int net_offline;

static int net_send( void *ctx, const unsigned char *buf, size_t len )
{
    int r = send( *(int *)ctx, buf, len, 0 );
    return r < 0 ? -1 : r;
}

static int net_recv( void *ctx, unsigned char *buf, size_t len )
{
    int r = recv( *(int *)ctx, buf, len, 0 );
    return r < 0 ? -1 : r;
}

static int net_load_ca( const char *path )
{
    FILE *f = fopen( path, "rb" );
    unsigned char *pem;
    long size;
    int ok = 0;

    if (!f) return 0;
    fseek( f, 0, SEEK_END );
    size = ftell( f );
    fseek( f, 0, SEEK_SET );
    if (size > 0 && size < NET_MAX && (pem = malloc( size + 1 )))
    {
        if (fread( pem, 1, size, f ) == (size_t)size)
        {
            pem[size] = 0;
            ok = mbedtls_x509_crt_parse( &net_ca, pem, size + 1 ) >= 0;
        }
        free( pem );
    }
    fclose( f );
    return ok;
}

static int net_connect( const char *host )
{
    struct addrinfo hints = { 0 }, *list, *a;
    struct timeval tv = { 8, 0 };
    int fd = -1;

    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo( host, "443", &hints, &list )) return -1;
    for (a = list; a && fd < 0; a = a->ai_next)
    {
        if ((fd = socket( a->ai_family, a->ai_socktype, a->ai_protocol )) < 0) continue;
        setsockopt( fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv) );
        setsockopt( fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv) );
        if (connect( fd, a->ai_addr, a->ai_addrlen )) { close( fd ); fd = -1; }
    }
    freeaddrinfo( list );
    return fd;
}

/* GET https://host/path. Devolve o corpo (com 0 no fim) se a resposta for 200.
 * *status recebe o codigo HTTP, ou 0 se nao deu para falar com o servidor. */
static char *net_get( const char *url, int *size, int *status )
{
    mbedtls_ssl_context ssl;
    mbedtls_ssl_config conf;
    char host[200], req[1024], *data = NULL, *body, *ret = NULL;
    const char *path;
    int fd, len = 0, cap = 0, r = 0, sent = 0, reqlen;

    *status = 0;
    if (strncmp( url, "https://", 8 ) || !(path = strchr( url + 8, '/' )) || path - url - 8 >= (int)sizeof(host)) return NULL;
    memcpy( host, url + 8, path - url - 8 );
    host[path - url - 8] = 0;
    reqlen = snprintf( req, sizeof(req), "GET %s HTTP/1.0\r\nHost: %s\r\nUser-Agent: GameNativePC-NX2\r\n"
                       "Accept-Encoding: identity\r\nConnection: close\r\n\r\n", path, host );
    if (reqlen >= (int)sizeof(req)) return NULL;
    if ((fd = net_connect( host )) < 0) return NULL;

    mbedtls_ssl_init( &ssl );
    mbedtls_ssl_config_init( &conf );
    if (mbedtls_ssl_config_defaults( &conf, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT )) goto done;
    mbedtls_ssl_conf_authmode( &conf, MBEDTLS_SSL_VERIFY_REQUIRED );
    mbedtls_ssl_conf_ca_chain( &conf, &net_ca, NULL );
    mbedtls_ssl_conf_rng( &conf, net_random, NULL );
    if (mbedtls_ssl_setup( &ssl, &conf ) || mbedtls_ssl_set_hostname( &ssl, host )) goto done;
    mbedtls_ssl_set_bio( &ssl, &fd, net_send, net_recv, NULL );
    if (mbedtls_ssl_handshake( &ssl )) goto done;
    while (sent < reqlen)
    {
        if ((r = mbedtls_ssl_write( &ssl, (const unsigned char *)req + sent, reqlen - sent )) <= 0) goto done;
        sent += r;
    }
    for (;;)
    {
        if (len + 4097 > cap)
        {
            char *more;
            cap = cap ? cap * 2 : 65536;
            if (cap > NET_MAX || !(more = realloc( data, cap ))) goto done;
            data = more;
        }
        r = mbedtls_ssl_read( &ssl, (unsigned char *)data + len, cap - len - 1 );
        if (r <= 0) break;
        len += r;
    }
    if (!data || len < 12 || strncmp( data, "HTTP/1.", 7 )) goto done;
    data[len] = 0;
    *status = atoi( data + 9 );
    if (*status != 200 || !(body = strstr( data, "\r\n\r\n" ))) goto done;
    body += 4;
    *size = len - (body - data);
    {   /* resposta cortada no meio nao vale */
        const char *h;
        for (h = data; h < body - 4; h++)
            if (!strncasecmp( h, "\r\nContent-Length:", 17 ) && atoi( h + 17 ) != *size) { *status = 0; goto done; }
    }
    memmove( data, body, *size );
    data[*size] = 0;
    ret = data;
    data = NULL;
done:
    free( data );
    mbedtls_ssl_free( &ssl );
    mbedtls_ssl_config_free( &conf );
    close( fd );
    return ret;
}

/* so letras e numeros, minusculos */
static void net_plain( const char *s, char *out, int size )
{
    int n = 0;
    for (; *s && n < size - 1; s++) if (isalnum( (unsigned char)*s ) && !(*s & 0x80)) out[n++] = tolower( (unsigned char)*s );
    out[n] = 0;
}

/* le uma string JSON (p aponta para depois da aspa) */
static const char *net_string( const char *p, char *out, int size )
{
    int n = 0;
    while (*p && *p != '"')
    {
        char c = *p++;
        if (c == '\\' && *p)
        {
            c = *p++;
            if (c == 'u')
            {
                unsigned u = 0;
                sscanf( p, "%4x", &u );
                for (int i = 0; i < 4 && *p; i++) p++;
                if (u >= 128) continue;
                c = u;
            }
        }
        if (n < size - 1) out[n++] = c;
    }
    out[n] = 0;
    return p;
}

/* 2: mesmo nome; 1: o resultado comeca pelo nome do jogo (subtitulo); 0: outro jogo */
static int net_match( const char *game, const char *found )
{
    char a[96], b[160];
    net_plain( game, a, sizeof(a) );
    net_plain( found, b, sizeof(b) );
    if (!a[0]) return 0;
    if (!strcmp( a, b )) return 2;
    if (strstr( b, "soundtrack" ) || strstr( b, "demo" )) return 0;
    return strlen( a ) >= 5 && !strncmp( a, b, strlen( a ) );
}

static void net_query( const char *s, char *out, int size )
{
    int n = 0;
    for (; *s && n < size - 4; s++)
    {
        if (isalnum( (unsigned char)*s )) out[n++] = *s;
        else n += snprintf( out + n, 4, "%%%02X", (unsigned char)*s );
    }
    out[n] = 0;
}

/* "items":[{"type":"app","name":"X",...,"id":123,...}] */
static int net_steam_id( const char *json, const char *game )
{
    const char *p = json;
    int best = 0, rank = 0;

    while ((p = strstr( p, "\"name\":\"" )))
    {
        char name[160];
        const char *id, *next;
        int m;

        p = net_string( p + 8, name, sizeof(name) );
        next = strstr( p, "\"name\":\"" );
        id = strstr( p, "\"id\":" );
        if (!id || (next && id > next)) continue;
        if ((m = net_match( game, name )) > rank) { rank = m; best = atoi( id + 5 ); }
    }
    return best;
}

/* "products":[{...,"title":"X",...,"coverVertical":"https://..."}] em qualquer ordem */
static int net_gog_cover( const char *json, const char *game, char *url, int size )
{
    const char *p = json;
    int rank = 0;

    while ((p = strstr( p, "\"coverVertical\":\"" )))
    {
        char link[400], title[160] = "";
        const char *t, *next;
        int m;

        p = net_string( p + 17, link, sizeof(link) );
        next = strstr( p, "\"coverVertical\":\"" );
        t = strstr( p, "\"title\":\"" );
        if (!t || (next && t > next)) continue;
        net_string( t + 9, title, sizeof(title) );
        if ((m = net_match( game, title )) > rank) { rank = m; snprintf( url, size, "%s", link ); }
    }
    return rank;
}

static int net_save( const char *url, const char *path, int *status )
{
    int size = 0, ok = 0;
    char *img = net_get( url, &size, status );
    FILE *f;

    if (img && size > 1024 && (unsigned char)img[0] == 0xff && (unsigned char)img[1] == 0xd8 && (f = fopen( path, "wb" )))
    {
        ok = fwrite( img, 1, size, f ) == (size_t)size;
        fclose( f );
        if (!ok) remove( path );
    }
    free( img );
    return ok;
}

/* 1: capa gravada; 0: a loja respondeu e nao tem; -1: sem rede ou erro, tentar outra vez */
static int net_cover( const char *game, const char *path )
{
    char query[300], url[512], *json;
    int size, status, id;

    net_query( game, query, sizeof(query) );
    snprintf( url, sizeof(url), "https://store.steampowered.com/api/storesearch/?term=%s&cc=us&l=english", query );
    if (!(json = net_get( url, &size, &status ))) return -1;
    id = net_steam_id( json, game );
    free( json );
    if (id > 0)
    {
        snprintf( url, sizeof(url), "https://cdn.cloudflare.steamstatic.com/steam/apps/%d/library_600x900.jpg", id );
        if (net_save( url, path, &status )) return 1;
        if (!status) return -1;
    }
    snprintf( url, sizeof(url), "https://catalog.gog.com/v1/catalog?query=like%%3A%s&limit=10&productType=in%%3Agame", query );
    if (!(json = net_get( url, &size, &status ))) return -1;
    id = net_gog_cover( json, game, url, sizeof(url) );
    free( json );
    if (!id) return 0;
    if (net_save( url, path, &status )) return 1;
    return status == 200 || status == 404 ? 0 : -1;
}


struct menu_game { char name[64], exe[512], cover[256], env[256]; u32 *pix; };

static const u16 menu_font[95][24] = {
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,96,96,96,96,96,96,96,96,96,96,0,0,96,96,96,0,0,0,0},
    {0,0,0,0,0,924,924,924,924,924,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,1632,1904,1840,816,4094,4094,920,408,408,2047,2047,204,204,206,230,0,0,0,0},
    {0,0,0,0,0,96,96,504,1020,892,108,108,124,504,992,1888,1888,1900,1020,504,96,96,96,0},
    {0,0,0,0,0,28,62,115,115,1086,1820,384,96,24,1934,1986,3264,3264,1984,1920,0,0,0,0},
    {0,0,0,0,0,240,504,284,28,60,56,124,3198,3302,4039,4039,1935,1934,2046,4088,0,0,0,0},
    {0,0,0,0,0,96,96,96,96,96,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,448,192,224,224,112,112,112,112,112,112,112,112,112,112,224,224,192,448,0},
    {0,0,0,0,0,56,48,112,112,224,224,224,224,224,224,224,224,224,224,112,112,48,56,0},
    {0,0,0,0,0,96,96,612,1020,504,504,1020,612,96,96,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,96,96,96,96,2046,2046,96,96,96,96,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,240,240,240,112,112,48,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,504,504,504,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,240,240,240,240,0,0,0,0},
    {0,0,0,0,0,1792,768,768,384,384,192,192,96,96,48,48,24,24,28,12,14,0,0,0},
    {0,0,0,0,0,240,504,924,924,1806,1806,1806,1902,1902,1806,1806,924,924,504,240,0,0,0,0},
    {0,0,0,0,0,248,252,236,224,224,224,224,224,224,224,224,224,224,2044,2044,0,0,0,0},
    {0,0,0,0,0,248,510,910,896,896,896,896,448,224,240,120,60,28,1022,1022,0,0,0,0},
    {0,0,0,0,0,248,1020,908,896,896,896,496,496,896,1792,1792,1794,902,1022,252,0,0,0,0},
    {0,0,0,0,0,960,992,992,1008,952,920,924,910,902,2046,2046,896,896,896,896,0,0,0,0},
    {0,0,0,0,0,1020,1020,12,12,12,252,508,900,1920,1792,1792,1920,902,510,248,0,0,0,0},
    {0,0,0,0,0,496,1016,828,28,12,494,1022,1950,1822,1806,1806,1820,1948,1016,496,0,0,0,0},
    {0,0,0,0,0,2046,2046,896,896,960,448,448,480,224,224,112,112,112,56,56,0,0,0,0},
    {0,0,0,0,0,496,1020,924,780,780,924,504,504,924,1806,1806,1806,924,1020,504,0,0,0,0},
    {0,0,0,0,0,248,508,924,910,1806,1806,1934,1950,2044,1912,1792,896,972,508,248,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,240,240,240,240,0,0,240,240,240,240,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,240,240,240,240,0,0,240,240,240,112,112,48,0,0},
    {0,0,0,0,0,0,0,0,0,1024,1920,2032,252,30,30,252,2032,1920,1024,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,2046,2046,0,0,2046,2046,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,2,30,254,1008,1920,1920,1008,254,30,2,0,0,0,0,0},
    {0,0,0,0,0,504,1020,908,896,896,448,224,224,112,112,112,0,112,112,112,0,0,0,0},
    {0,0,0,0,0,0,496,1016,1820,1550,2022,2023,1651,1587,1587,1587,1651,2023,1990,14,1564,2040,992,0},
    {0,0,0,0,0,240,240,496,504,504,408,924,924,924,1020,2046,1806,1806,1806,3591,0,0,0,0},
    {0,0,0,0,0,510,1022,1934,1806,1806,910,510,1022,1806,1806,1806,1806,1806,2046,510,0,0,0,0},
    {0,0,0,0,0,992,2040,1592,28,28,28,30,30,30,28,28,28,1592,2040,992,0,0,0,0},
    {0,0,0,0,0,254,510,910,1934,1806,1806,1806,1806,1806,1806,1806,1934,910,510,254,0,0,0,0},
    {0,0,0,0,0,2044,2044,28,28,28,28,1020,1020,28,28,28,28,28,2044,2044,0,0,0,0},
    {0,0,0,0,0,2044,2044,28,28,28,28,1020,1020,28,28,28,28,28,28,28,0,0,0,0},
    {0,0,0,0,0,1008,2040,1596,28,30,14,14,1998,1998,1806,1822,1820,1852,2040,1008,0,0,0,0},
    {0,0,0,0,0,1806,1806,1806,1806,1806,1806,2046,2046,1806,1806,1806,1806,1806,1806,1806,0,0,0,0},
    {0,0,0,0,0,1020,1020,224,224,224,224,224,224,224,224,224,224,224,1020,1020,0,0,0,0},
    {0,0,0,0,0,1016,1016,896,896,896,896,896,896,896,896,896,898,966,510,252,0,0,0,0},
    {0,0,0,0,0,1806,1934,910,462,238,254,254,254,510,462,974,910,1934,1806,3854,0,0,0,0},
    {0,0,0,0,0,28,28,28,28,28,28,28,28,28,28,28,28,28,2044,2044,0,0,0,0},
    {0,0,0,0,0,1806,1950,1950,1950,1950,2046,1782,1782,1782,1638,1542,1542,1542,1542,1542,0,0,0,0},
    {0,0,0,0,0,1822,1822,1822,1854,1854,1854,1902,1902,1902,1998,1998,1998,1934,1934,1806,0,0,0,0},
    {0,0,0,0,0,240,1020,924,1806,1806,1806,1806,1806,1806,1806,1806,1806,924,1020,240,0,0,0,0},
    {0,0,0,0,0,508,1020,1948,1820,1820,1820,1948,1020,508,28,28,28,28,28,28,0,0,0,0},
    {0,0,0,0,0,240,1020,924,1806,1806,1806,1806,1806,1806,1806,1806,1806,924,1020,496,896,768,0,0},
    {0,0,0,0,0,510,1022,910,1806,1806,1806,910,510,510,462,910,910,1806,1806,3598,0,0,0,0},
    {0,0,0,0,0,504,1020,796,526,14,30,252,504,992,1920,1792,1794,1934,1022,504,0,0,0,0},
    {0,0,0,0,0,2046,2046,224,224,224,224,224,224,224,224,224,224,224,224,224,0,0,0,0},
    {0,0,0,0,0,1806,1806,1806,1806,1806,1806,1806,1806,1806,1806,1806,1806,1950,1020,504,0,0,0,0},
    {0,0,0,0,0,1806,1806,1806,1806,1804,924,924,924,924,408,504,504,504,240,240,0,0,0,0},
    {0,0,0,0,0,3591,3591,3591,3591,3687,1782,1782,1782,1782,2046,1950,1950,1950,1948,924,0,0,0,0},
    {0,0,0,0,0,1806,1806,924,924,504,504,240,240,240,504,504,924,924,1806,3855,0,0,0,0},
    {0,0,0,0,0,3591,1806,1806,924,924,504,504,240,240,224,224,224,224,224,224,0,0,0,0},
    {0,0,0,0,0,2046,2046,1920,1920,960,480,480,240,112,120,60,28,30,2046,2046,0,0,0,0},
    {0,0,0,0,0,496,496,112,112,112,112,112,112,112,112,112,112,112,112,112,112,496,496,0},
    {0,0,0,0,0,14,12,28,24,24,48,48,96,96,192,192,384,384,896,768,1792,0,0,0},
    {0,0,0,0,0,248,248,224,224,224,224,224,224,224,224,224,224,224,224,224,224,248,248,0},
    {0,0,0,0,0,240,504,504,924,1806,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,4095},
    {0,0,0,0,28,56,48,96,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,504,1020,1924,1792,2040,2046,1822,1806,1934,2046,1912,0,0,0,0},
    {0,0,0,0,0,14,14,14,14,494,1022,1950,1822,1806,1806,1806,1822,1950,1022,494,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,1008,1016,572,28,28,28,28,28,572,1016,496,0,0,0,0},
    {0,0,0,0,0,1792,1792,1792,1792,1912,2044,1950,1934,1806,1806,1806,1934,1950,2044,1912,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,496,1020,1820,1806,2046,2046,14,14,1564,2044,1008,0,0,0,0},
    {0,0,0,0,0,2016,2016,112,112,2044,2044,112,112,112,112,112,112,112,112,112,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,1912,2044,1950,1934,1806,1806,1806,1934,1950,2044,1912,1792,900,1020,504},
    {0,0,0,0,0,28,28,28,28,508,1020,924,924,1820,1820,1820,1820,1820,1820,1820,0,0,0,0},
    {0,0,0,0,224,224,224,0,0,252,252,224,224,224,224,224,224,224,2046,2046,0,0,0,0},
    {0,0,0,0,224,224,224,0,0,252,252,224,224,224,224,224,224,224,224,224,224,224,254,126},
    {0,0,0,0,0,28,28,28,28,1948,924,476,252,252,252,476,988,924,1820,1820,0,0,0,0},
    {0,0,0,0,0,126,126,112,112,112,112,112,112,112,112,112,112,112,2032,2016,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,958,2046,1766,1638,1638,1638,1638,1638,1638,1638,1638,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,508,1020,924,924,1820,1820,1820,1820,1820,1820,1820,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,240,1020,924,1806,1806,1806,1806,1806,924,1020,240,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,494,1022,1950,1822,1806,1806,1806,1822,1950,1022,494,14,14,14,14},
    {0,0,0,0,0,0,0,0,0,1912,2044,1950,1934,1806,1806,1806,1934,1950,2044,1912,1792,1792,1792,1792},
    {0,0,0,0,0,0,0,0,0,1976,2040,1144,56,56,56,56,56,56,56,56,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,504,1020,796,28,252,1016,992,896,900,1020,504,0,0,0,0},
    {0,0,0,0,0,0,112,112,112,2046,2046,112,112,112,112,112,112,112,2032,2016,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,910,910,910,910,910,910,910,924,924,1020,1016,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,1806,1806,1804,924,924,924,440,504,504,240,240,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,3079,3591,3591,1638,1782,1782,1782,2046,1950,924,924,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,1950,924,1016,504,240,240,240,504,924,1948,1806,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,1806,1806,1822,924,924,952,504,504,240,240,224,112,112,62,30},
    {0,0,0,0,0,0,0,0,0,2044,2044,896,960,480,240,120,56,28,2044,2044,0,0,0,0},
    {0,0,0,0,0,960,992,224,96,96,96,96,112,124,124,112,96,96,96,96,224,992,960,0},
    {0,0,0,0,0,96,96,96,96,96,96,96,96,96,96,96,96,96,96,96,96,96,96,96},
    {0,0,0,0,0,60,124,112,96,96,96,96,224,992,960,224,96,96,96,96,112,124,60,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,1084,2046,962,0,0,0,0,0,0,0,0,0},
};

static u32 *menu_px;
static u32 menu_stride;

static void menu_rect( int x, int y, int w, int h, u32 color )
{
    for (int j = y < 0 ? 0 : y; j < y + h && j < 720; j++)
        for (int i = x < 0 ? 0 : x; i < x + w && i < 1280; i++) menu_px[j * menu_stride + i] = color;
}

static int menu_en;
static const char *menu_tr( const char *s )
{
    static const char *const t[][2] = {
        {"Geral","General"},
        {"Graficos","Graphics"},
        {"Emulacao","Emulation"},
        {"Controle","Controls"},
        {"Avancado","Advanced"},
        {"Padrao","Default"},
        {"Ligado","On"},
        {"Desligado","Off"},
        {"Ligada","On"},
        {"Desligada","Off"},
        {"Sem limite","No limit"},
        {"Contador FPS / GPU / RAM","FPS / GPU / RAM counter"},
        {"Limite de FPS","FPS limit"},
        {"Sincronia vertical","VSync"},
        {"Filtro anisotropico","Anisotropic filtering"},
        {"Memoria de video","Video memory"},
        {"Threads de shader","Shader threads"},
        {"Blocos multiplos (FEX)","Multiblock (FEX)"},
        {"Ordem de memoria TSO","TSO memory ordering"},
        {"x87 com menos precisao","Reduced x87 precision"},
        {"Nucleos para o jogo","CPU cores for the game"},
        {"Controle como teclado/mouse","Gamepad as keyboard/mouse"},
        {"Velocidade da camera","Camera speed"},
        {"Controle HID","HID gamepad"},
        {"Coletor de memoria Unity","Unity garbage collector"},
        {"Registro (log)","Logging"},
        {"So erros","Errors only"},
        {"Nenhum","None"},
        {"Completo","Full"},
        {"Nome","Name"},
        {"Nome do jogo","Game name"},
        {"Variaveis extras","Extra variables"},
        {"(nenhuma)","(none)"},
        {"Remover da lista","Remove from list"},
        {"A de novo para remover","Press A again to remove"},
        {"(os arquivos ficam)","(files are kept)"},
        {"Biblioteca","Library"},
        {"Buscando a capa...","Looking for the cover..."},
        {"Este jogo e de 32 bits","This is a 32-bit game"},
        {"Por enquanto so rodam jogos de 64 bits.","Only 64-bit games run for now."},
        {"A: voltar","A: back"},
        {"O jogo deu um erro","The game crashed"},
        {"O app parou de repente","The app stopped unexpectedly"},
        {"Se voce fechou pelo botao HOME, ignore.","If you closed it with HOME, ignore this."},
        {"Ultimas linhas do registro:","Last log lines:"},
        {"A: continuar","A: continue"},
        {"Adicionar jogo","Add game"},
        {"Nenhum jogo. Aperte X para adicionar.","No games. Press X to add one."},
        {"Nenhuma pasta ou .exe aqui","No folders or .exe here"},
        {"[pasta] ","[folder] "},
        {"A: jogar   Y: configuracoes   X: adicionar jogo   +: sair   -: English","A: play   Y: settings   X: add game   +: exit   -: Portugues"},
        {"L/R: aba   Cima/Baixo: opcao   Esquerda/Direita: mudar   B: salvar e voltar","L/R: tab   Up/Down: option   Left/Right: change   B: save and back"},
        {"A: entrar ou escolher   B: voltar   +: cancelar","A: open or select   B: back   +: cancel"},
    };
    for (unsigned i = 0; menu_en && i < sizeof(t) / sizeof(t[0]); i++) if (!strcmp( s, t[i][0] )) return t[i][1];
    return s;
}

static void menu_text( int x, int y, const char *s, int scale, u32 color )
{
    s = menu_tr( s );
    for (; *s; s++, x += 12 * scale)
    {
        if (*s < 32 || *s > 126) continue;
        for (int j = 0; j < 24; j++)
            for (int i = 0; i < 12; i++)
                if (menu_font[*s - 32][j] & (1 << i)) menu_rect( x + i * scale, y + j * scale, scale, scale, color );
    }
}

static void menu_center( int y, const char *s, int scale, u32 color )
{
    s = menu_tr( s );
    menu_text( 640 - (int)strlen( s ) * 6 * scale, y, s, scale, color );
}

static void menu_cover( const struct menu_game *g, int cx, int cy, int w, int h, int dim )
{
    int x0 = cx - w / 2, y0 = cy - h / 2;
    if (!g->pix)
    {
        menu_rect( x0, y0, w, h, dim ? RGBA8_MAXALPHA( 30, 38, 52 ) : RGBA8_MAXALPHA( 42, 71, 94 ) );
        return;
    }
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++)
        {
            int x = x0 + i, y = y0 + j;
            u32 c;
            if (x < 0 || x >= 1280 || y < 0 || y >= 720) continue;
            c = g->pix[(j * COVER_H / h) * COVER_W + i * COVER_W / w];
            if (dim) c = ((c >> 2) & 0x003f3f3f) | 0xff000000;
            menu_px[y * menu_stride + x] = c;
        }
}

/* capa: .raw 300x450 RGBA, ou JPG/PNG qualquer, cortado no centro e reduzido para 300x450 */
static u32 *menu_read_cover( const char *path )
{
    const char *ext = strrchr( path, '.' );
    u32 *pix = malloc( COVER_W * COVER_H * 4 );
    char sd[800];
    int w, h, n;

    if (!pix) return NULL;
    snprintf( sd, sizeof(sd), "sdmc:%s", path );
    if (ext && !strcasecmp( ext, ".raw" ))
    {
        FILE *c = fopen( sd, "rb" );
        if (c)
        {
            size_t got = fread( pix, 4, COVER_W * COVER_H, c );
            fclose( c );
            if (got == COVER_W * COVER_H) return pix;
        }
    }
    else if (stbi_info( sd, &w, &h, &n ) && w > 0 && h > 0 && w <= 4096 && h <= 4096)
    {
        unsigned char *img = stbi_load( sd, &w, &h, &n, 4 );
        if (img)
        {
            int cw = w, ch = w * COVER_H / COVER_W, x, y;
            if (ch > h) { ch = h; cw = h * COVER_W / COVER_H; }
            if (cw < 1) cw = 1;
            if (ch < 1) ch = 1;
            for (y = 0; y < COVER_H; y++)
            {
                int y0 = (h - ch) / 2 + y * ch / COVER_H, y1 = (h - ch) / 2 + (y + 1) * ch / COVER_H;
                if (y1 <= y0) y1 = y0 + 1;
                for (x = 0; x < COVER_W; x++)
                {
                    int x0 = (w - cw) / 2 + x * cw / COVER_W, x1 = (w - cw) / 2 + (x + 1) * cw / COVER_W;
                    unsigned sum[3] = { 0, 0, 0 }, count = 0, i, j;
                    if (x1 <= x0) x1 = x0 + 1;
                    for (j = y0; j < y1; j++)
                        for (i = x0; i < x1; i++, count++)
                        {
                            const unsigned char *p = img + 4 * ((size_t)j * w + i);
                            sum[0] += p[0]; sum[1] += p[1]; sum[2] += p[2];
                        }
                    pix[y * COVER_W + x] = RGBA8_MAXALPHA( sum[0] / count, sum[1] / count, sum[2] / count );
                }
            }
            stbi_image_free( img );
            return pix;
        }
    }
    free( pix );
    return NULL;
}

/* a capa da lista; sem ela, uma imagem na pasta do jogo */
static void menu_find_cover( struct menu_game *g )
{
    static const char *const names[] = { "capa.jpg", "capa.png", "cover.jpg", "cover.png", "library_600x900.jpg", "capa.raw" };
    char path[600], *slash;
    unsigned i;

    g->pix = NULL;
    if (g->cover[0] && (g->pix = menu_read_cover( g->cover ))) return;
    for (i = 0; i < sizeof(names) / sizeof(names[0]); i++)
    {
        snprintf( path, sizeof(path), "%s", g->exe );
        if (!(slash = strrchr( path, '/' ))) return;
        snprintf( slash + 1, sizeof(path) - (slash + 1 - path), "%s", names[i] );
        if ((g->pix = menu_read_cover( path ))) return;
    }
}

static void menu_begin( const char *title );
static void menu_end( const char *help );

/* jogos sem capa: busca pela internet e grava capa.jpg na pasta do jogo.
 * capa.nao guarda o nome ja procurado sem resultado. */
static void menu_fetch_covers( struct menu_game *games, int n )
{
    int i, net = 0, ca = 0;

    for (i = 0; i < n && !net_offline; i++)
    {
        struct menu_game *g = &games[i];
        char path[600], mark[600], old[64] = "", *slash;
        FILE *f;
        int r;

        if (g->pix) continue;
        snprintf( path, sizeof(path), "sdmc:%s", g->exe );
        if (!(slash = strrchr( path, '/' ))) continue;
        snprintf( mark, sizeof(mark), "%.*scapa.nao", (int)(slash + 1 - path), path );
        snprintf( slash + 1, sizeof(path) - (slash + 1 - path), "capa.jpg" );
        if ((f = fopen( mark, "r" )))
        {
            if (fgets( old, sizeof(old), f )) old[strcspn( old, "\r\n" )] = 0;
            fclose( f );
            if (!strcmp( old, g->name )) continue;
        }
        menu_begin( "GameNativePC NX2" );
        menu_center( 320, "Buscando a capa...", 2, RGBA8_MAXALPHA( 102, 192, 244 ) );
        menu_center( 390, g->name, 1, RGBA8_MAXALPHA( 255, 255, 255 ) );
        menu_end( "" );
        if (!net)
        {
            if (R_FAILED( socketInitializeDefault() )) { net_offline = 1; break; }
            net = 1;
#if MBEDTLS_VERSION_MAJOR >= 3
            psa_crypto_init();
#endif
            mbedtls_x509_crt_init( &net_ca );
            ca = net_load_ca( "sdmc:" WINE_DIR "/cacert.pem" ) || net_load_ca( "sdmc:/GameNativePC-NX2/cacert.pem" );
            if (!ca) fprintf( stderr, "nro: capa: sem cacert.pem\n" );
        }
        if (!ca) break;
        r = net_cover( g->name, path );
        fprintf( stderr, "nro: capa de %s: %d\n", g->name, r );
        if (r > 0) { remove( mark ); g->pix = menu_read_cover( path + 5 ); }
        else if (!r && (f = fopen( mark, "w" ))) { fprintf( f, "%s\n", g->name ); fclose( f ); }
        else if (r < 0) net_offline = 1;  /* nao insiste nesta abertura */
    }
    if (net)
    {
        mbedtls_x509_crt_free( &net_ca );
        socketExit();
    }
}

static int menu_load( struct menu_game *games )
{
    char line[1100];
    int n = 0;
    FILE *f = fopen( "sdmc:" WINE_DIR "/games.txt", "r" );

    if (!f) return 0;
    while (n < MENU_MAX && fgets( line, sizeof(line), f ))
    {
        struct menu_game *g = &games[n];
        char *field[4] = { line, "", "", "" }, *p;
        int k = 1;

        line[strcspn( line, "\r\n" )] = 0;
        if (!line[0] || line[0] == '#') continue;
        for (p = line; *p && k < 4; p++) if (*p == '|') { *p = 0; field[k++] = p + 1; }
        if (!field[1][0]) continue;
        snprintf( g->name, sizeof(g->name), "%s", field[0] );
        snprintf( g->exe, sizeof(g->exe), "%s", field[1] );
        snprintf( g->cover, sizeof(g->cover), "%s", field[2] );
        snprintf( g->env, sizeof(g->env), "%s", field[3] );
        menu_find_cover( g );
        n++;
    }
    fclose( f );
    return n;
}


/* Ajustes por jogo. A primeira escolha ("Padrao") nao grava nada e vale o env.txt.
 * Chave com ponto entra no DXVK_CONFIG; valor @ remove a variavel. */
struct menu_opt { int tab; const char *label, *key; const char *names[6], *values[6]; };
static const char *const menu_tabs[] = { "Geral", "Graficos", "Emulacao", "Controle", "Avancado" };
#define TABS 5
static const struct menu_opt menu_opts[] =
{
    { 0, "Contador FPS / GPU / RAM", "SG_HUD", { "Padrao", "Ligado", "Desligado" }, { 0, "1", "@" } },
    { 1, "Limite de FPS", "DXVK_FRAME_RATE", { "Padrao", "30", "40", "60", "Sem limite" }, { 0, "30", "40", "60", "0" } },
    { 1, "Sincronia vertical", "dxgi.syncInterval", { "Padrao", "Ligada", "Desligada" }, { 0, "1", "0" } },
    { 1, "Filtro anisotropico", "d3d11.samplerAnisotropy", { "Padrao", "2x", "4x", "8x", "16x" }, { 0, "2", "4", "8", "16" } },
    { 1, "Memoria de video", "dxgi.maxDeviceMemory", { "Padrao", "1 GB", "2 GB", "3 GB", "4 GB" }, { 0, "1024", "2048", "3072", "4096" } },
    { 1, "Threads de shader", "dxvk.numCompilerThreads", { "Padrao", "1", "2", "3", "4" }, { 0, "1", "2", "3", "4" } },
    { 2, "Blocos multiplos (FEX)", "FEX_MULTIBLOCK", { "Padrao", "Ligado", "Desligado" }, { 0, "1", "0" } },
    { 2, "Ordem de memoria TSO", "FEX_TSOENABLED", { "Padrao", "Ligada", "Desligada" }, { 0, "1", "0" } },
    { 2, "x87 com menos precisao", "FEX_X87REDUCEDPRECISION", { "Padrao", "Ligado", "Desligado" }, { 0, "1", "0" } },
    { 2, "Nucleos para o jogo", "WINE_CPU_TOPOLOGY", { "Padrao", "2", "3", "4" }, { 0, "2", "3", "4" } },
    { 3, "Controle como teclado/mouse", "SG_KBM", { "Padrao", "Ligado", "Desligado" }, { 0, "1", "@" } },
    { 3, "Velocidade da camera", "SG_SENS", { "Padrao", "50%", "75%", "100%", "150%", "200%" }, { 0, "50", "75", "100", "150", "200" } },
    { 3, "Controle HID", "WINE_HORIZON_HID_PAD", { "Padrao", "Ligado", "Desligado" }, { 0, "1", "0" } },
    { 4, "Coletor de memoria Unity", "GC_DONT_GC", { "Padrao", "Desligado", "Ligado" }, { 0, "1", "@" } },
    { 4, "Registro (log)", "WINEDEBUG", { "Padrao", "So erros", "Nenhum", "Completo" }, { 0, "err+all", "-all", "err+all,warn+module,+loaddll,+process" } },
};
#define NOPTS ((int)(sizeof(menu_opts) / sizeof(menu_opts[0])))

static Framebuffer menu_fb;
static PadState menu_pad;

static u64 menu_input(void)
{
    padUpdate( &menu_pad );
    return padGetButtonsDown( &menu_pad );
}

static void menu_begin( const char *title )
{
    u32 stride;
    menu_px = framebufferBegin( &menu_fb, &stride );
    menu_stride = stride / 4;
    menu_rect( 0, 0, 1280, 720, RGBA8_MAXALPHA( 23, 26, 33 ) );
    menu_rect( 0, 0, 1280, 80, RGBA8_MAXALPHA( 27, 40, 56 ) );
    menu_text( 32, 16, title, 2, RGBA8_MAXALPHA( 255, 255, 255 ) );
    menu_text( 1110, 28, "MEGASLAVMAN", 1, RGBA8_MAXALPHA( 143, 152, 160 ) );
}

static void menu_end( const char *help )
{
    menu_rect( 0, 672, 1280, 48, RGBA8_MAXALPHA( 27, 40, 56 ) );
    menu_center( 684, help, 1, RGBA8_MAXALPHA( 143, 152, 160 ) );
    framebufferEnd( &menu_fb );
}

static int menu_keyboard( const char *title, char *text, int size )
{
    SwkbdConfig kbd;
    char out[256] = "";
    Result rc;

    if (R_FAILED( swkbdCreate( &kbd, 0 ) )) return 0;
    swkbdConfigMakePresetDefault( &kbd );
    swkbdConfigSetGuideText( &kbd, menu_tr( title ) );
    swkbdConfigSetInitialText( &kbd, text );
    rc = swkbdShow( &kbd, out, sizeof(out) );
    swkbdClose( &kbd );
    if (R_FAILED( rc )) return 0;
    snprintf( text, size, "%s", out );
    return 1;
}

static void menu_cfg_path( const struct menu_game *g, char *path, int size )
{
    u32 h = 2166136261u;
    for (const char *p = g->exe; *p; p++) h = (h ^ (unsigned char)*p) * 16777619u;
    snprintf( path, size, "sdmc:" WINE_DIR "/config/%08x.cfg", h );
}

/* sel[i] = escolha de menu_opts[i]; extra = linha livre CHAVE=VALOR; CHAVE=VALOR */
static void menu_cfg_load( const struct menu_game *g, int *sel, char *extra, int extra_size )
{
    char path[600], line[512], *eq;
    FILE *f;

    memset( sel, 0, NOPTS * sizeof(*sel) );
    extra[0] = 0;
    menu_cfg_path( g, path, sizeof(path) );
    if (!(f = fopen( path, "r" ))) return;
    while (fgets( line, sizeof(line), f ))
    {
        line[strcspn( line, "\r\n" )] = 0;
        if (!(eq = strchr( line, '=' ))) continue;
        *eq++ = 0;
        if (!strcmp( line, "EXTRA" )) { snprintf( extra, extra_size, "%s", eq ); continue; }
        for (int i = 0; i < NOPTS; i++)
            if (!strcmp( line, menu_opts[i].key ))
                for (int v = 1; v < 6 && menu_opts[i].values[v]; v++)
                    if (!strcmp( eq, menu_opts[i].values[v] )) sel[i] = v;
    }
    fclose( f );
}

static void menu_cfg_save( const struct menu_game *g, const int *sel, const char *extra )
{
    char path[600];
    FILE *f;

    mkdir( "sdmc:" WINE_DIR "/config", 0777 );
    menu_cfg_path( g, path, sizeof(path) );
    if (!(f = fopen( path, "w" ))) return;
    for (int i = 0; i < NOPTS; i++)
        if (sel[i]) fprintf( f, "%s=%s\n", menu_opts[i].key, menu_opts[i].values[sel[i]] );
    if (extra[0]) fprintf( f, "EXTRA=%s\n", extra );
    fclose( f );
}

static void menu_set( const char *key, const char *value )
{
    fprintf( stderr, "nro: ajuste %s=%s\n", key, value );
    if (!strcmp( value, "@" )) unsetenv( key );
    else if (strchr( key, '.' ))
    {
        const char *old = getenv( "DXVK_CONFIG" );
        char all[1024];
        snprintf( all, sizeof(all), "%s%s%s = %s", old ? old : "dxvk.numCompilerThreads = 2", "; ", key, value );
        setenv( "DXVK_CONFIG", all, 1 );
    }
    else setenv( key, value, 1 );
}

static void menu_cfg_apply( const struct menu_game *g )
{
    int sel[NOPTS];
    char extra[256], *p, *next, *eq;

    menu_cfg_load( g, sel, extra, sizeof(extra) );
    for (int i = 0; i < NOPTS; i++)
        if (sel[i]) menu_set( menu_opts[i].key, menu_opts[i].values[sel[i]] );
    for (p = extra; p && *p; p = next)
    {
        if ((next = strchr( p, ';' ))) *next++ = 0;
        while (*p == ' ') p++;
        if (!(eq = strchr( p, '=' )) || eq == p) continue;
        *eq = 0;
        menu_set( p, eq + 1 );
    }
}

static void menu_save_list( const struct menu_game *games, int n )
{
    FILE *f = fopen( "sdmc:" WINE_DIR "/games.txt", "w" );
    if (!f) return;
    fprintf( f, "# Nome|programa.exe|capa (300x450 RGBA)|env extra (opcional)\n" );
    for (int i = 0; i < n; i++)
        fprintf( f, "%s|%s|%s|%s\n", games[i].name, games[i].exe, games[i].cover, games[i].env );
    fclose( f );
}

/* Retorna 1 se o jogo deve sair da lista. */
static int menu_settings( struct menu_game *g, int *renamed )
{
    int sel[NOPTS], tab = 0, row = 0, confirm = 0, remove_game = 0;
    char extra[256];

    menu_cfg_load( g, sel, extra, sizeof(extra) );
    while (appletMainLoop())
    {
        int idx[8], rows = 0, total;
        u64 down = menu_input();

        for (int i = 0; i < NOPTS; i++) if (menu_opts[i].tab == tab) idx[rows++] = i;
        total = rows + (tab == 0 ? 3 : 0);  /* Geral: nome, variaveis, remover */
        if (down & (HidNpadButton_B | HidNpadButton_Plus)) break;
        if (down & (HidNpadButton_L | HidNpadButton_R))
        {
            tab = (tab + (down & HidNpadButton_R ? 1 : TABS - 1)) % TABS;
            row = confirm = 0;
            continue;
        }
        if (down & HidNpadButton_AnyUp) { row = (row + total - 1) % total; confirm = 0; }
        if (down & HidNpadButton_AnyDown) { row = (row + 1) % total; confirm = 0; }
        if (row < rows && (down & (HidNpadButton_AnyLeft | HidNpadButton_AnyRight | HidNpadButton_A)))
        {
            const struct menu_opt *o = &menu_opts[idx[row]];
            int count = 0;
            while (count < 6 && o->names[count]) count++;
            sel[idx[row]] = (sel[idx[row]] + (down & HidNpadButton_AnyLeft ? count - 1 : 1)) % count;
        }
        else if (tab == 0 && (down & HidNpadButton_A))
        {
            if (row == rows && menu_keyboard( "Nome do jogo", g->name, sizeof(g->name) ))
            {
                for (char *p = g->name; *p; p++) if (*p == '|') *p = ' ';
                *renamed = 1;
            }
            else if (row == rows + 1) menu_keyboard( "CHAVE=VALOR; CHAVE=VALOR", extra, sizeof(extra) );
            else if (row == rows + 2)
            {
                if (confirm) { remove_game = 1; break; }
                confirm = 1;
            }
        }

        menu_begin( g->name );
        for (int t = 0, x = 32; t < TABS; t++)
        {
            int w = (int)strlen( menu_tr( menu_tabs[t] ) ) * 24 + 40;
            if (t == tab) menu_rect( x, 96, w, 60, RGBA8_MAXALPHA( 102, 192, 244 ) );
            menu_text( x + 20, 102, menu_tabs[t], 2, t == tab ? RGBA8_MAXALPHA( 23, 26, 33 ) : RGBA8_MAXALPHA( 199, 213, 224 ) );
            x += w + 12;
        }
        for (int i = 0; i < total; i++)
        {
            int y = 180 + i * 72;
            const char *label, *value;
            menu_rect( 32, y, 1216, 62, i == row ? RGBA8_MAXALPHA( 42, 71, 94 ) : RGBA8_MAXALPHA( 30, 38, 52 ) );
            if (i < rows) { label = menu_opts[idx[i]].label; value = menu_opts[idx[i]].names[sel[idx[i]]]; }
            else if (i == rows) { label = "Nome"; value = g->name; }
            else if (i == rows + 1) { label = "Variaveis extras"; value = extra[0] ? extra : "(nenhuma)"; }
            else { label = "Remover da lista"; value = confirm ? "A de novo para remover" : "(os arquivos ficam)"; }
            menu_text( 56, y + 19, label, 1, RGBA8_MAXALPHA( 255, 255, 255 ) );
            {
                char shortv[48];
                snprintf( shortv, sizeof(shortv), "%.40s", menu_tr( value ) );
                menu_text( 1224 - (int)strlen( shortv ) * 12, y + 19, shortv, 1, RGBA8_MAXALPHA( 102, 192, 244 ) );
            }
        }
        menu_end( "L/R: aba   Cima/Baixo: opcao   Esquerda/Direita: mudar   B: salvar e voltar" );
    }
    if (!remove_game) menu_cfg_save( g, sel, extra );
    return remove_game;
}

#define BROWSE_MAX 512
struct menu_entry { char name[256]; int dir; };

static int menu_cmp( const void *a, const void *b )
{
    const struct menu_entry *x = a, *y = b;
    return x->dir != y->dir ? y->dir - x->dir : strcasecmp( x->name, y->name );
}

static int menu_list_dir( const char *dir, struct menu_entry *list )
{
    char path[800];
    struct dirent *e;
    struct stat st;
    int n = 0;
    DIR *d;

    snprintf( path, sizeof(path), "sdmc:%s/", dir );
    if (!(d = opendir( path ))) return 0;
    while (n < BROWSE_MAX && (e = readdir( d )))
    {
        size_t len = strlen( e->d_name );
        int isdir;
        if (e->d_name[0] == '.') continue;
        snprintf( path, sizeof(path), "sdmc:%s/%s", dir, e->d_name );
        isdir = !stat( path, &st ) && S_ISDIR( st.st_mode );
        if (!isdir && (len < 4 || strcasecmp( e->d_name + len - 4, ".exe" ))) continue;
        snprintf( list[n].name, sizeof(list[n].name), "%s", e->d_name );
        list[n++].dir = isdir;
    }
    closedir( d );
    qsort( list, n, sizeof(*list), menu_cmp );
    return n;
}

/* Escolhe um .exe no cartao e acrescenta o jogo. Retorna 1 se acrescentou. */
static int menu_add( struct menu_game *g )
{
    static struct menu_entry list[BROWSE_MAX];
    char dir[512] = "/GameNativePC-NX2/games", path[800];
    struct stat st;
    int n, sel = 0;

    /* sem a pasta padrao no cartao, comeca na do Wine */
    if (stat( "sdmc:/GameNativePC-NX2/games", &st )) strcpy( dir, "/switch/wine/drive_c" );
    n = menu_list_dir( dir, list );

    while (appletMainLoop())
    {
        u64 down = menu_input();
        char *slash;

        if (down & HidNpadButton_Plus) return 0;
        if (down & HidNpadButton_B)
        {
            if (!dir[0]) return 0;
            if ((slash = strrchr( dir, '/' ))) *slash = 0;
            n = menu_list_dir( dir, list );
            sel = 0;
        }
        if (n && (down & HidNpadButton_AnyUp)) sel = (sel + n - 1) % n;
        if (n && (down & HidNpadButton_AnyDown)) sel = (sel + 1) % n;
        if (n && (down & HidNpadButton_A))
        {
            if (list[sel].dir)
            {
                size_t len = strlen( dir );
                snprintf( dir + len, sizeof(dir) - len, "/%s", list[sel].name );
                n = menu_list_dir( dir, list );
                sel = 0;
            }
            else
            {
                memset( g, 0, sizeof(*g) );
                slash = strrchr( dir, '/' );
                snprintf( g->name, sizeof(g->name), "%.63s", slash ? slash + 1 : list[sel].name );
                menu_keyboard( "Nome do jogo", g->name, sizeof(g->name) );
                if (!g->name[0]) return 0;
                for (char *p = g->name; *p; p++) if (*p == '|') *p = ' ';
                snprintf( g->exe, sizeof(g->exe), "%s/%s", dir, list[sel].name );
                menu_find_cover( g );
                return 1;
            }
        }

        menu_begin( "Adicionar jogo" );
        menu_text( 32, 96, dir[0] ? dir : "/", 1, RGBA8_MAXALPHA( 143, 152, 160 ) );
        for (int i = sel > 9 ? sel - 9 : 0, row = 0; i < n && row < 10; i++, row++)
        {
            char name[96];
            int y = 132 + row * 53;
            menu_rect( 32, y, 1216, 46, i == sel ? RGBA8_MAXALPHA( 42, 71, 94 ) : RGBA8_MAXALPHA( 30, 38, 52 ) );
            snprintf( name, sizeof(name), "%s%.80s", list[i].dir ? menu_tr( "[pasta] " ) : "", list[i].name );
            menu_text( 56, y + 11, name, 1, list[i].dir ? RGBA8_MAXALPHA( 199, 213, 224 ) : RGBA8_MAXALPHA( 102, 192, 244 ) );
        }
        if (!n) menu_center( 360, "Nenhuma pasta ou .exe aqui", 1, RGBA8_MAXALPHA( 199, 213, 224 ) );
        menu_end( "A: entrar ou escolher   B: voltar   +: cancelar" );
    }
    return 0;
}

/* aviso: a ultima partida terminou mal (le o registro da execucao anterior) */
static void menu_last_error(void)
{
    static char tail[5][100], error[4][100];
    char name[64] = "", line[1024];
    int ntail = 0, nerr = 0, closed = 0, i;
    FILE *f;

    if (!(f = fopen( "sdmc:" WINE_DIR "/running.txt", "r" ))) return;
    if (fgets( name, sizeof(name), f )) name[strcspn( name, "\r\n" )] = 0;
    fclose( f );
    remove( "sdmc:" WINE_DIR "/running.txt" );
    if (!(f = fopen( MENU_PREV_LOG, "r" ))) return;
    while (fgets( line, sizeof(line), f ))
    {
        line[strcspn( line, "\r\n" )] = 0;
        for (i = 0; line[i]; i++) if (line[i] < 32 || line[i] > 126) line[i] = ' ';
        if (strstr( line, "nro: exit:" )) closed = 1;
        if (!nerr && (strstr( line, "Unhandled exception" ) || strstr( line, "Unhandled page fault" )))
            snprintf( error[nerr++], sizeof(error[0]), "%.96s", line );
        else if (nerr && nerr < 4 && line[0]) snprintf( error[nerr++], sizeof(error[0]), "%.96s", line );
        if (line[0] && !strstr( line, "trace:" )) snprintf( tail[ntail++ % 5], sizeof(tail[0]), "%.96s", line );
    }
    fclose( f );
    if (!nerr && closed) return;

    while (appletMainLoop())
    {
        if (menu_input() & (HidNpadButton_A | HidNpadButton_B | HidNpadButton_Plus)) break;
        menu_begin( "GameNativePC NX2" );
        menu_center( 140, nerr ? "O jogo deu um erro" : "O app parou de repente", 2, RGBA8_MAXALPHA( 255, 120, 100 ) );
        menu_center( 204, name, 1, RGBA8_MAXALPHA( 255, 255, 255 ) );
        if (!nerr) menu_center( 250, "Se voce fechou pelo botao HOME, ignore.", 1, RGBA8_MAXALPHA( 199, 213, 224 ) );
        menu_text( 48, 320, "Ultimas linhas do registro:", 1, RGBA8_MAXALPHA( 102, 192, 244 ) );
        if (nerr)
            for (i = 0; i < nerr; i++) menu_text( 48, 360 + i * 32, error[i], 1, RGBA8_MAXALPHA( 199, 213, 224 ) );
        else
            for (i = ntail > 5 ? ntail - 5 : 0; i < ntail; i++)
                menu_text( 48, 360 + (i - (ntail > 5 ? ntail - 5 : 0)) * 32, tail[i % 5], 1, RGBA8_MAXALPHA( 199, 213, 224 ) );
        menu_end( "A: continuar" );
    }
}

/* o motor so roda programas de 64 bits: 1 se o .exe for de 32 bits (cabecalho PE, i386) */
static int menu_is_32bit( const char *exe )
{
    unsigned char h[64], pe[6];
    char path[600];
    FILE *f;
    int r = 0;

    /* com as DLLs de 32 bits no cartao o motor roda o jogo por WoW64 */
    if ((f = fopen( "sdmc:" WINE_DIR "/lib/wine/i386-windows/ntdll.dll", "rb" ))) { fclose( f ); return 0; }
    snprintf( path, sizeof(path), "sdmc:%s", exe );
    if (!(f = fopen( path, "rb" ))) return 0;
    if (fread( h, 1, 64, f ) == 64 && h[0] == 'M' && h[1] == 'Z' &&
        !fseek( f, h[60] | h[61] << 8 | h[62] << 16 | (long)h[63] << 24, SEEK_SET ) && fread( pe, 1, 6, f ) == 6)
        r = pe[0] == 'P' && pe[1] == 'E' && !pe[2] && !pe[3] && pe[4] == 0x4c && pe[5] == 0x01;
    fclose( f );
    return r;
}

static void menu_32bit_warning( const char *name )
{
    while (appletMainLoop())
    {
        if (menu_input() & (HidNpadButton_A | HidNpadButton_B | HidNpadButton_Plus)) break;
        menu_begin( "GameNativePC NX2" );
        menu_center( 250, "Este jogo e de 32 bits", 2, RGBA8_MAXALPHA( 255, 120, 100 ) );
        menu_center( 330, name, 1, RGBA8_MAXALPHA( 255, 255, 255 ) );
        menu_center( 390, "Por enquanto so rodam jogos de 64 bits.", 1, RGBA8_MAXALPHA( 199, 213, 224 ) );
        menu_end( "A: voltar" );
    }
}

/* Returns the program to run, NULL to leave the app. With no games.txt returns "" (run.txt decides). */
static char *game_menu(void)
{
    static struct menu_game games[MENU_MAX];
    static char chosen[512];
    int n = menu_load( games ), sel = 0, start = 0, i;
    FILE *f;

    chosen[0] = 0;
    if ((f = fopen( "sdmc:" WINE_DIR "/games.txt", "r" ))) fclose( f );
    else return chosen;
    if ((f = fopen( "sdmc:" WINE_DIR "/last-game.txt", "r" )))
    {
        if (fscanf( f, "%d", &sel ) != 1) sel = 0;
        fclose( f );
    }
    if (sel < 0 || sel >= n) sel = 0;
    if (R_FAILED( framebufferCreate( &menu_fb, nwindowGetDefault(), 1280, 720, PIXEL_FORMAT_RGBA_8888, 2 ) )) return chosen;
    framebufferMakeLinear( &menu_fb );
    padConfigureInput( 1, HidNpadStyleSet_NpadStandard );
    padInitializeDefault( &menu_pad );
    if ((f = fopen( "sdmc:" WINE_DIR "/lang.txt", "r" ))) { menu_en = fgetc( f ) == 'e'; fclose( f ); }
    menu_last_error();
    menu_fetch_covers( games, n );

    while (appletMainLoop() && !start)
    {
        u64 down = menu_input();

        if (down & HidNpadButton_Plus) break;
        if (down & HidNpadButton_Minus)
        {
            menu_en = !menu_en;
            if ((f = fopen( "sdmc:" WINE_DIR "/lang.txt", "w" ))) { fputs( menu_en ? "en\n" : "pt\n", f ); fclose( f ); }
        }
        if (n && (down & HidNpadButton_AnyLeft)) sel = (sel + n - 1) % n;
        if (n && (down & HidNpadButton_AnyRight)) sel = (sel + 1) % n;
        if (n && (down & HidNpadButton_A))
        {
            if (menu_is_32bit( games[sel].exe )) menu_32bit_warning( games[sel].name );
            else start = 1;
            continue;
        }
        if ((down & HidNpadButton_X) && n < MENU_MAX && menu_add( &games[n] ))
        {
            sel = n++;
            menu_save_list( games, n );
            menu_fetch_covers( games, n );
        }
        if (n && (down & HidNpadButton_Y))
        {
            int renamed = 0;
            if (menu_settings( &games[sel], &renamed ))
            {
                free( games[sel].pix );
                memmove( &games[sel], &games[sel + 1], (n - sel - 1) * sizeof(games[0]) );
                n--;
                if (sel >= n) sel = 0;
                renamed = 1;
            }
            if (renamed) { menu_save_list( games, n ); menu_fetch_covers( games, n ); }
        }

        menu_begin( "GameNativePC NX2" );
        menu_text( 32, 100, "Biblioteca", 1, RGBA8_MAXALPHA( 102, 192, 244 ) );
        if (n > 2 || (n == 2 && sel == 1)) menu_cover( &games[(sel + n - 1) % n], 310, 350, 240, 360, 1 );
        if (n > 2 || (n == 2 && sel == 0)) menu_cover( &games[(sel + 1) % n], 970, 350, 240, 360, 1 );
        if (n)
        {
            menu_rect( 640 - 156, 350 - 231, 312, 462, RGBA8_MAXALPHA( 102, 192, 244 ) );
            menu_cover( &games[sel], 640, 350, COVER_W, COVER_H, 0 );
            menu_center( 600, games[sel].name, 2, RGBA8_MAXALPHA( 255, 255, 255 ) );
        }
        else menu_center( 340, "Nenhum jogo. Aperte X para adicionar.", 1, RGBA8_MAXALPHA( 199, 213, 224 ) );
        menu_end( "A: jogar   Y: configuracoes   X: adicionar jogo   +: sair   -: English" );
    }
    framebufferClose( &menu_fb );
    if (!start) { for (i = 0; i < n; i++) free( games[i].pix ); return NULL; }
    if ((f = fopen( "sdmc:" WINE_DIR "/last-game.txt", "w" ))) { fprintf( f, "%d\n", sel ); fclose( f ); }
    if (games[sel].env[0])  /* per-game settings, over env.txt */
    {
        char path[600], line[512], *eq;
        snprintf( path, sizeof(path), "sdmc:%s", games[sel].env );
        if ((f = fopen( path, "r" )))
        {
            while (fgets( line, sizeof(line), f ))
            {
                line[strcspn( line, "\r\n" )] = 0;
                if (line[0] == '#' || !(eq = strchr( line, '=' )) || eq == line) continue;
                *eq = 0;
                setenv( line, eq + 1, 1 );
                fprintf( stderr, "nro: %s %s=%s\n", games[sel].env, line, eq + 1 );
            }
            fclose( f );
        }
    }
    menu_cfg_apply( &games[sel] );
    if ((f = fopen( "sdmc:" WINE_DIR "/running.txt", "w" ))) { fprintf( f, "%s\n", games[sel].name ); fclose( f ); }
    for (i = 0; i < n; i++) free( games[i].pix );
    snprintf( chosen, sizeof(chosen), "%s", games[sel].exe );
    fprintf( stderr, "nro: menu -> %s\n", chosen );
    return chosen;
}
