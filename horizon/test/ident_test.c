/* Host check: cc ident_test.c */
#define HORIZON_IDENT_TEST
#include <assert.h>
#include <stdint.h>
#include <stdio.h>

#include "../src/horizon_ident.c"
#define ID(p, c) horizon_path_identity( p, c )

int main(void)
{
    /* dev_t is a signed short and wineserver does dev % DEVICE_HASH_SIZE, so keep it positive */
    assert( (short)identity_dev( 0xffff0000u ) > 0 && (short)identity_dev( 0x80000000u ) > 0 );
    assert( identity_dev( 0 ) == 1 && identity_dev( 0x80000000u ) == 1 );
    assert( ID( "/GameNativePC-NX2/wine", NULL ) == ID( "sdmc:/GameNativePC-NX2/wine/", NULL ) );
    assert( ID( "/GameNativePC-NX2/wine", NULL ) == ID( "/Steamgrator//./WINE", NULL ) );
    assert( ID( "/GameNativePC-NX2/wine", NULL ) == ID( "/GameNativePC-NX2/prefix/../wine", NULL ) );
    assert( ID( "wine", "sdmc:/GameNativePC-NX2" ) == ID( "/GameNativePC-NX2/wine", NULL ) );
    assert( ID( "../wine", "/GameNativePC-NX2/prefix" ) == ID( "/GameNativePC-NX2/wine", NULL ) );
    assert( ID( "/", NULL ) == ID( "sdmc:", NULL ) );
    assert( ID( "/", NULL ) == ID( "/..", NULL ) );
    assert( ID( "/GameNativePC-NX2/wine", NULL ) != ID( "/GameNativePC-NX2/prefix", NULL ) );
    assert( ID( "/GameNativePC-NX2/prefix/drive_c", NULL ) != ID( "/", NULL ) );
    puts( "ident ok" );
    return 0;
}
