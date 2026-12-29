/* Horizon display driver, linked into win32u since there is no explorer to load a .drv.
 * Vulkan and GL surfaces use the same window as the framebuffer, which gives it up while they live. */
#if 0
#pragma makedep unix
#endif

#include "config.h"

#include <stdarg.h>
#include <stdio.h>
#include <time.h>
#include <stdint.h>
#include <stdlib.h>
#include <pthread.h>
#include <dlfcn.h>

#include "ntstatus.h"
#define WIN32_NO_STATUS
#include "windef.h"
#include "winbase.h"
#include "ntgdi.h"
#include "ntuser.h"
#include "wine/gdi_driver.h"
#include "wine/debug.h"
#include "wine/opengl_driver.h"
#include "wine/vulkan.h"
#include "wine/vulkan_driver.h"

WINE_DEFAULT_DEBUG_CHANNEL(horizon);

extern void horizon_video_size( int *width, int *height );
extern void horizon_video_blit( int x, int y, const uint32_t *src, int src_stride, int width, int height );
extern void *horizon_video_take_window(void);
extern void horizon_video_release_window(void);
extern void horizon_video_set_gdi_on_top( int on );
extern void horizon_video_set_zoom( int x, int y, int w, int h );
extern int horizon_chain_due(void);
extern void hidpad_pump(void);

static HWND vulkan_hwnd;  /* the window whose Vulkan surface has the screen */
static int vulkan_hwnd_surfaces;  /* a VMR9 presenter adds a second one */

/* a focused GDI window (a message box) goes over the Vulkan one */
static void update_gdi_on_top(void)
{
    HWND fg = NtUserGetForegroundWindow(), vk = vulkan_hwnd;
    int on = 0;

    if (vk && fg) on = NtUserGetAncestor( fg, GA_ROOT ) != NtUserGetAncestor( vk, GA_ROOT );
    /* a hidden window keeping the focus mustn't cover the game */
    if (on && !(NtUserGetWindowLongW( fg, GWL_STYLE ) & WS_VISIBLE)) on = 0;
    horizon_video_set_gdi_on_top( on );
}

extern int horizon_input_poll( int *x, int *y, int *buttons );
extern int horizon_input_keys( unsigned short *vks, int *downs, int max, int *wheel );
extern int horizon_input_look( int *dx, int *dy );
extern int horizon_input_kbm_game(void);
extern int horizon_input_text( unsigned short *vks, unsigned short *chars, int *up );
extern void horizon_video_clear( int x, int y, int width, int height );
extern void horizon_video_hold( int on );

static int screen_width, screen_height;

static BOOL intersect( RECT *dst, const RECT *a, const RECT *b )
{
    dst->left   = max( a->left, b->left );
    dst->top    = max( a->top, b->top );
    dst->right  = min( a->right, b->right );
    dst->bottom = min( a->bottom, b->bottom );
    return dst->left < dst->right && dst->top < dst->bottom;
}

static BOOL same_rect( const RECT *a, const RECT *b )
{
    return a->left == b->left && a->top == b->top && a->right == b->right && a->bottom == b->bottom;
}

/* visible rects, from WindowPosChanged */
#define MAX_WINDOWS 256
static struct
{
    HWND hwnd;
    RECT visible;
    uint32_t *image;      /* what the window last drew, to put it back when uncovered */
    RECT image_rect;      /* in window coordinates */
    unsigned long order;  /* higher draws later */
} windows[MAX_WINDOWS];
static unsigned long window_order;
static pthread_mutex_t windows_lock = PTHREAD_MUTEX_INITIALIZER;

static void set_window_rect( HWND hwnd, const RECT *visible )
{
    int i, free_slot = -1;

    pthread_mutex_lock( &windows_lock );
    for (i = 0; i < MAX_WINDOWS; i++)
    {
        if (windows[i].hwnd == hwnd) break;
        if (!windows[i].hwnd && free_slot < 0) free_slot = i;
    }
    if (i == MAX_WINDOWS) i = free_slot;
    if (i >= 0)
    {
        if (windows[i].hwnd != hwnd) windows[i].order = ++window_order;
        windows[i].hwnd = hwnd;
        if (visible) windows[i].visible = *visible;
        else
        {
            windows[i].hwnd = 0;
            free( windows[i].image );
            windows[i].image = NULL;
        }
    }
    pthread_mutex_unlock( &windows_lock );
}

static BOOL get_window_visible( HWND hwnd, RECT *rect )
{
    BOOL ret = FALSE;
    int i;

    pthread_mutex_lock( &windows_lock );
    for (i = 0; i < MAX_WINDOWS; i++)
        if (windows[i].hwnd == hwnd)
        {
            *rect = windows[i].visible;
            ret = TRUE;
            break;
        }
    pthread_mutex_unlock( &windows_lock );
    return ret;
}

static void raise_window( HWND hwnd )
{
    int i;

    pthread_mutex_lock( &windows_lock );
    for (i = 0; i < MAX_WINDOWS; i++)
        if (windows[i].hwnd == hwnd) windows[i].order = ++window_order;
    pthread_mutex_unlock( &windows_lock );
}

static void keep_image( HWND hwnd, const RECT *rect, const RECT *part, const uint32_t *bits, int stride )
{
    int i, y, width = rect->right - rect->left, height = rect->bottom - rect->top;

    if (width <= 0 || height <= 0) return;
    pthread_mutex_lock( &windows_lock );
    for (i = 0; i < MAX_WINDOWS; i++)
    {
        RECT copy = *part;

        if (windows[i].hwnd != hwnd) continue;
        if (!windows[i].image || !same_rect( &windows[i].image_rect, rect ))
        {
            free( windows[i].image );
            windows[i].image = malloc( (size_t)width * height * 4 );
            windows[i].image_rect = *rect;
            copy = *rect;  /* a new copy takes the whole surface */
        }
        if (windows[i].image)
            for (y = copy.top; y < copy.bottom; y++)
                memcpy( windows[i].image + (size_t)(y - rect->top) * width + (copy.left - rect->left),
                        bits + (size_t)(y - rect->top) * stride + (copy.left - rect->left),
                        (size_t)(copy.right - copy.left) * 4 );
        break;
    }
    pthread_mutex_unlock( &windows_lock );
}

static void redraw_area( const RECT *area )
{
    unsigned long done = 0;

    pthread_mutex_lock( &windows_lock );
    for (;;)
    {
        RECT image, part;
        int i, next = -1, width;

        for (i = 0; i < MAX_WINDOWS; i++)
            if (windows[i].hwnd && windows[i].image && windows[i].order > done &&
                (next < 0 || windows[i].order < windows[next].order)) next = i;
        if (next < 0) break;
        done = windows[next].order;
        image = windows[next].image_rect;
        width = image.right - image.left;
        image.left += windows[next].visible.left;
        image.right += windows[next].visible.left;
        image.top += windows[next].visible.top;
        image.bottom += windows[next].visible.top;
        if (!intersect( &part, &image, area ) || !intersect( &part, &part, &windows[next].visible )) continue;
        horizon_video_blit( part.left, part.top,
                            windows[next].image + (size_t)(part.top - image.top) * width + (part.left - image.left),
                            width, part.right - part.left, part.bottom - part.top );
    }
    pthread_mutex_unlock( &windows_lock );
}

/* Nobody paints the desktop here: when a window leaves a place, clear it and put back what was under. */
static void move_window( HWND hwnd, const RECT *new_rect )
{
    RECT old;
    BOOL had = get_window_visible( hwnd, &old );

    set_window_rect( hwnd, new_rect );
    if (!had || old.right <= old.left || old.bottom <= old.top) return;
    if (new_rect && same_rect( &old, new_rect )) return;
    horizon_video_hold( 1 );
    horizon_video_clear( old.left, old.top, old.right - old.left, old.bottom - old.top );
    redraw_area( &old );
    if (new_rect) redraw_area( new_rect );
    horizon_video_hold( 0 );
}

static BOOL get_window_origin( HWND hwnd, POINT *pt )
{
    BOOL ret = FALSE;
    int i;

    pthread_mutex_lock( &windows_lock );
    for (i = 0; i < MAX_WINDOWS; i++)
        if (windows[i].hwnd == hwnd)
        {
            pt->x = windows[i].visible.left;
            pt->y = windows[i].visible.top;
            ret = TRUE;
            break;
        }
    pthread_mutex_unlock( &windows_lock );
    return ret;
}

static void horizon_surface_set_clip( struct window_surface *surface, const RECT *rects, UINT count )
{
    /* no clipping against other windows yet */
}

/* 0.0.28: what each window shows, saved to the SD card: tela-<hwnd>.bmp and .txt */
static void hz_ascii( char *out, int size, const WCHAR *in, int len )
{
    int i;
    for (i = 0; i < len && i < size - 1; i++) out[i] = in[i] >= 32 && in[i] < 127 ? in[i] : '?';
    out[i] = 0;
}

static void hz_describe( FILE *f, HWND hwnd, int depth, int *left )
{
    WCHAR cls[64], text[256];
    UNICODE_STRING name = { 0, sizeof(cls), cls };
    char acls[64], atext[256];
    int len;
    HWND child;

    if ((*left)-- <= 0) return;
    len = NtUserGetClassName( hwnd, FALSE, &name );
    hz_ascii( acls, sizeof(acls), cls, len );
    len = NtUserInternalGetWindowText( hwnd, text, 255 );
    hz_ascii( atext, sizeof(atext), text, len );
    fprintf( f, "%*s%p classe \"%s\" estilo %08x texto \"%s\"\n", depth * 2, "", hwnd, acls,
             (unsigned int)NtUserGetWindowLongW( hwnd, GWL_STYLE ), atext );
    if (depth >= 4) return;
    for (child = NtUserGetWindowRelative( hwnd, GW_CHILD ); child && *left > 0;
         child = NtUserGetWindowRelative( child, GW_HWNDNEXT ))
        hz_describe( f, child, depth + 1, left );
}

static void hz_dump_window( HWND hwnd, const RECT *rect, int stride, const void *bits )
{
    static struct { HWND hwnd; int count; time_t last; } seen[16];
    int i, y, left = 80, w = rect->right - rect->left, h = rect->bottom - rect->top;
    unsigned char head[54] = { 'B', 'M' };
    struct timespec now;
    char path[64];
    FILE *f;

    if (w <= 0 || h <= 0 || w > stride) return;
    for (i = 0; i < 16; i++) if (seen[i].hwnd == hwnd || !seen[i].hwnd) break;
    if (i == 16) return;
    clock_gettime( CLOCK_MONOTONIC, &now );
    if (seen[i].count >= 200 || (seen[i].count >= 6 && now.tv_sec < seen[i].last + 2)) return;
    seen[i].hwnd = hwnd; seen[i].count++; seen[i].last = now.tv_sec;

    snprintf( path, sizeof(path), "sdmc:/GameNativePC-NX2/tela-%x.bmp", (unsigned int)HandleToULong( hwnd ));
    if ((f = fopen( path, "wb" )))
    {
        head[10] = 54; head[14] = 40; head[26] = 1; head[28] = 32;
        for (i = 0; i < 4; i++)
        {
            head[2 + i] = (unsigned int)(54 + w * h * 4) >> (8 * i);
            head[18 + i] = (unsigned int)w >> (8 * i);
            head[22 + i] = (unsigned int)-h >> (8 * i);  /* top-down */
        }
        fwrite( head, 1, sizeof(head), f );
        for (y = 0; y < h; y++) fwrite( (const uint32_t *)bits + y * stride, 4, w, f );
        fclose( f );
    }
    snprintf( path, sizeof(path), "sdmc:/GameNativePC-NX2/tela-%x.txt", (unsigned int)HandleToULong( hwnd ));
    if ((f = fopen( path, "w" )))
    {
        hz_describe( f, hwnd, 0, &left );
        fclose( f );
    }
}

/* 0.0.26: which windows draw, where and how big; a line only when something changes */
static void hz_log_window( HWND hwnd, POINT origin, const RECT *rect, const RECT *dirty )
{
    static struct { HWND hwnd; int x, y, w, h; DWORD style, ex; } seen[64];
    static int next, lines;
    DWORD style = NtUserGetWindowLongW( hwnd, GWL_STYLE ), ex = NtUserGetWindowLongW( hwnd, GWL_EXSTYLE );
    int i, w = rect->right - rect->left, h = rect->bottom - rect->top;

    for (i = 0; i < 64; i++) if (seen[i].hwnd == hwnd) break;
    if (i < 64 && seen[i].x == origin.x && seen[i].y == origin.y && seen[i].w == w && seen[i].h == h &&
        seen[i].style == style && seen[i].ex == ex) return;
    if (i == 64) i = next++ % 64;
    seen[i].hwnd = hwnd; seen[i].x = origin.x; seen[i].y = origin.y; seen[i].w = w; seen[i].h = h;
    seen[i].style = style; seen[i].ex = ex;
    if (lines++ >= 300) return;
    ERR( "[E2e4] janela %p em (%d,%d) %dx%d estilo %08x ex %08x visivel %u mudou %s\n", hwnd, (int)origin.x,
         (int)origin.y, w, h, (int)style, (int)ex, !!(style & WS_VISIBLE), wine_dbgstr_rect( dirty ) );
}

/* both rects in window-visible coordinates */
static BOOL horizon_surface_flush( struct window_surface *surface, const RECT *rect, const RECT *dirty,
                                   const BITMAPINFO *color_info, const void *color_bits, BOOL shape_changed,
                                   const BITMAPINFO *shape_info, const void *shape_bits )
{
    int stride = color_info->bmiHeader.biWidth;
    const uint32_t *src;
    POINT origin;
    RECT r;

    if (color_info->bmiHeader.biBitCount != 32)
    {
        TRACE( "hwnd %p: %u bpp, not drawn\n", surface->hwnd, color_info->bmiHeader.biBitCount );
        return TRUE;
    }
    if (!get_window_origin( surface->hwnd, &origin ))
    {
        TRACE( "hwnd %p: no position yet, not drawn\n", surface->hwnd );
        return TRUE;
    }
    if (!intersect( &r, rect, dirty ))
    {
        TRACE( "hwnd %p: rect %s dirty %s don't meet\n", surface->hwnd, wine_dbgstr_rect( rect ), wine_dbgstr_rect( dirty ) );
        return TRUE;
    }
    hz_log_window( surface->hwnd, origin, rect, dirty );
    hz_dump_window( surface->hwnd, rect, stride, color_bits );
    TRACE( "hwnd %p: blit %s at (%d,%d), width %d\n", surface->hwnd, wine_dbgstr_rect( &r ), (int)origin.x,
           (int)origin.y, stride );

    src = (const uint32_t *)color_bits + (r.top - rect->top) * stride + (r.left - rect->left);
    keep_image( surface->hwnd, rect, &r, color_bits, stride );
    horizon_video_blit( origin.x + r.left, origin.y + r.top, src, stride,
                        r.right - r.left, r.bottom - r.top );
    return TRUE;
}

static void horizon_surface_destroy( struct window_surface *surface )
{
    TRACE( "surface %p\n", surface );
}

static const struct window_surface_funcs horizon_surface_funcs =
{
    horizon_surface_set_clip,
    horizon_surface_flush,
    horizon_surface_destroy
};

static BOOL HORIZON_CreateWindowSurface( HWND hwnd, BOOL layered, const RECT *surface_rect,
                                         struct window_surface **surface )
{
    char buffer[FIELD_OFFSET( BITMAPINFO, bmiColors[256] )];
    BITMAPINFO *info = (BITMAPINFO *)buffer;
    int width = surface_rect->right - surface_rect->left, height = surface_rect->bottom - surface_rect->top;
    struct window_surface *previous = *surface;

    if (NtUserGetAncestor( hwnd, GA_PARENT ) != NtUserGetDesktopWindow()) return FALSE;  /* top-level only */
    if (previous && previous->funcs == &horizon_surface_funcs &&
        same_rect( &previous->rect, surface_rect )) return TRUE;

    memset( info, 0, sizeof(*info) );
    info->bmiHeader.biSize        = sizeof(info->bmiHeader);
    info->bmiHeader.biWidth       = width;
    info->bmiHeader.biHeight      = -height;  /* top-down */
    info->bmiHeader.biPlanes      = 1;
    info->bmiHeader.biBitCount    = 32;
    info->bmiHeader.biSizeImage   = width * height * 4;
    info->bmiHeader.biCompression = BI_RGB;

    if (previous) window_surface_release( previous );
    *surface = window_surface_create( sizeof(struct window_surface), &horizon_surface_funcs, hwnd,
                                      surface_rect, info, 0 );
    TRACE( "hwnd %p rect %s -> %p\n", hwnd, wine_dbgstr_rect( surface_rect ), *surface );
    return TRUE;
}

/* There's no window manager to give focus, and some games pause while unfocused.
 * Activation has to run on the window's own thread. */
static HWND activate_hwnd;

static BOOL can_activate( HWND hwnd )
{
    DWORD style = NtUserGetWindowLongW( hwnd, GWL_STYLE ), ex_style = NtUserGetWindowLongW( hwnd, GWL_EXSTYLE );

    if (!(style & WS_VISIBLE) || (style & (WS_DISABLED | WS_CHILD))) return FALSE;
    return !(ex_style & (WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW));
}

/* An active window can still lack keyboard focus, and the pad's buttons are keys. */
static void activate_if_unfocused(void)
{
    static HWND logged;
    DWORD tid = HandleToULong( NtCurrentTeb()->ClientId.UniqueThread );
    GUITHREADINFO info = { .cbSize = sizeof(info) };
    HWND hwnd = activate_hwnd, fg;

    {
        static int calls;
        static DWORD seen[8];
        int i;

        for (i = 0; i < 8 && seen[i] && seen[i] != tid; i++);
        if (i < 8 && !seen[i] && calls++ < 8)
        {
            seen[i] = tid;
            ERR( "first call from %04x: activate_hwnd %p (thread %04x)\n", (int)tid, hwnd,
                 hwnd ? (int)NtUserGetWindowThread( hwnd, NULL ) : 0 );
        }
    }
    if (!hwnd || NtUserGetWindowThread( hwnd, NULL ) != tid) return;
    fg = NtUserGetForegroundWindow();
    NtUserGetGUIThreadInfo( tid, &info );
    if (logged != hwnd)
    {
        logged = hwnd;
        ERR( "hwnd %p: foreground %p, active %p, focus %p, visible %u\n", hwnd, fg, info.hwndActive,
             info.hwndFocus, !!(NtUserGetWindowLongW( hwnd, GWL_STYLE ) & WS_VISIBLE) );
    }
    if (!can_activate( hwnd )) return;
    if (!fg || !(NtUserGetWindowLongW( fg, GWL_STYLE ) & WS_VISIBLE))
    {
        ERR( "foreground %p: activating %p\n", fg, hwnd );
        NtUserSetForegroundWindow( hwnd );
        return;
    }
    if (fg == hwnd && info.hwndActive == hwnd && !info.hwndFocus)
    {
        ERR( "hwnd %p active without focus: focusing it\n", hwnd );
        NtUserSetFocus( hwnd );
    }
    if (fg == hwnd && info.hwndFocus == hwnd)
    {
        /* Some games wait for a first mouse move. The server has no pointer position until then,
         * so move it once per focused window. */
        static HWND moved_for;
        if (moved_for != hwnd)
        {
            extern int horizon_video_cursor( int *x, int *y, int *w, int *h, const uint32_t **pixels );
            INPUT input = { .type = INPUT_MOUSE };
            const uint32_t *pixels;
            int x, y, w, h;

            moved_for = hwnd;
            horizon_video_cursor( &x, &y, &w, &h, &pixels );
            input.mi.dx = x;
            input.mi.dy = y;
            input.mi.dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE;
            ERR( "hwnd %p focused: pointer placed at %d,%d\n", hwnd, x, y );
            NtUserSendHardwareInput( 0, 0, &input, 0 );
        }
    }
}

/* 0.0.30: full screen for the focused window */
static BOOL window_has_image( HWND hwnd )
{
    BOOL ret = FALSE;
    int i;

    pthread_mutex_lock( &windows_lock );
    for (i = 0; i < MAX_WINDOWS; i++)
        if (windows[i].hwnd == hwnd) ret = windows[i].image != NULL;
    pthread_mutex_unlock( &windows_lock );
    return ret;
}

/* one note each time the focused window, or whether it has drawn, changes */
static void hz_note_focus( HWND hwnd, const RECT *r, BOOL drawn )
{
    static HWND last;
    static BOOL last_drawn;
    static int notes;
    int left = 40;
    FILE *f;

    if (hwnd == last && drawn == last_drawn) return;
    last = hwnd;
    last_drawn = drawn;
    if (notes >= 60 || !(f = fopen( "sdmc:/GameNativePC-NX2/janelas.txt", notes ? "a" : "w" ))) return;
    notes++;
    fprintf( f, "--- %u ms: foco %p em %d,%d %dx%d %s\n", (unsigned int)NtGetTickCount(), hwnd,
             (int)r->left, (int)r->top, (int)(r->right - r->left), (int)(r->bottom - r->top),
             drawn ? "ja desenhou" : "sem desenho" );
    fflush( f );
    hz_describe( f, hwnd, 0, &left );
    fclose( f );
}

static void hz_update_zoom(void)
{
    HWND hwnd = NtUserGetForegroundWindow();
    RECT r;

    if (!hwnd || !get_window_visible( hwnd, &r )) hwnd = activate_hwnd;
    if (hwnd && get_window_visible( hwnd, &r ))
    {
        BOOL drawn = window_has_image( hwnd );

        hz_note_focus( hwnd, &r, drawn );
        /* a window that hasn't drawn yet keeps the view as it was */
        if (drawn) horizon_video_set_zoom( r.left, r.top, r.right - r.left, r.bottom - r.top );
    }
    else
        horizon_video_set_zoom( 0, 0, 0, 0 );
}

static void HORIZON_WindowPosChanged( HWND hwnd, HWND insert_after, HWND owner_hint, UINT swp_flags,
                                      const struct window_rects *new_rects, struct window_surface *surface )
{
    if (NtUserGetAncestor( hwnd, GA_PARENT ) != NtUserGetDesktopWindow()) return;
    TRACE( "hwnd %p visible %s flags %#x\n", hwnd, wine_dbgstr_rect( &new_rects->visible ), swp_flags );
    if (swp_flags & SWP_HIDEWINDOW)
    {
        move_window( hwnd, NULL );
        update_gdi_on_top();
        return;
    }
    /* WS_VISIBLE may not be set yet: activate_if_unfocused checks it */
    if ((swp_flags & SWP_SHOWWINDOW) &&
        !(NtUserGetWindowLongW( hwnd, GWL_EXSTYLE ) & (WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW)))
    {
        ERR( "hwnd %p shown (flags %#x): the window to keep focused\n", hwnd, swp_flags );
        activate_hwnd = hwnd;
    }
    move_window( hwnd, &new_rects->visible );
    if (swp_flags & SWP_SHOWWINDOW) raise_window( hwnd );
    update_gdi_on_top();
}

static void HORIZON_ActivateWindow( HWND hwnd, HWND previous )
{
    TRACE( "hwnd %p previous %p (vulkan %p)\n", hwnd, previous, vulkan_hwnd );
    raise_window( hwnd );
    update_gdi_on_top();
}

static void HORIZON_DestroyWindow( HWND hwnd )
{
    move_window( hwnd, NULL );
    if (hwnd == vulkan_hwnd) { vulkan_hwnd = 0; vulkan_hwnd_surfaces = 0; }
    if (hwnd == activate_hwnd) activate_hwnd = 0;
    update_gdi_on_top();
}

static BOOL HORIZON_CreateWindow( HWND hwnd )
{
    return TRUE;
}

static BOOL HORIZON_CreateDesktop( const WCHAR *name, UINT width, UINT height )
{
    return TRUE;
}

static UINT HORIZON_UpdateDisplayDevices( const struct gdi_device_manager *device_manager, void *param )
{
    static const DWORD source_flags = DISPLAY_DEVICE_ATTACHED_TO_DESKTOP | DISPLAY_DEVICE_PRIMARY_DEVICE |
                                      DISPLAY_DEVICE_VGA_COMPATIBLE;
    struct pci_id pci_id = { 0 };
    struct gdi_monitor monitor = { 0 };
    DEVMODEW mode = { 0 }, current;

    monitor.rc_monitor.right = screen_width;
    monitor.rc_monitor.bottom = screen_height;
    monitor.rc_work = monitor.rc_monitor;
    mode.dmSize = sizeof(mode);
    mode.dmFields = DM_DISPLAYORIENTATION | DM_PELSWIDTH | DM_PELSHEIGHT | DM_BITSPERPEL |
                    DM_DISPLAYFLAGS | DM_DISPLAYFREQUENCY;
    mode.dmBitsPerPel = 32;
    mode.dmPelsWidth = screen_width;
    mode.dmPelsHeight = screen_height;
    mode.dmDisplayFrequency = 60;
    current = mode;
    current.dmFields |= DM_POSITION;

    device_manager->add_gpu( "Horizon", &pci_id, NULL, param );
    device_manager->add_source( "Default", source_flags, NtUserGetSystemDpiForProcess( NULL ), param );
    device_manager->add_monitor( &monitor, param );
    device_manager->add_modes( &current, 1, &mode, param );
    return STATUS_SUCCESS;
}

static LONG HORIZON_ChangeDisplaySettings( LPDEVMODEW displays, LPCWSTR primary_name, HWND hwnd,
                                           DWORD flags, LPVOID lpvoid )
{
    return DISP_CHANGE_SUCCESSFUL;
}

/* win32_surface becomes VK_NN_vi_surface on the default window; one surface at a time owns the screen */

typedef struct
{
    VkStructureType sType;
    const void *pNext;
    VkFlags flags;
    void *window;
} vi_surface_create_info;  /* VkViSurfaceCreateInfoNN: not in Wine's headers */
#define VI_SURFACE_CREATE_INFO_NN ((VkStructureType)1000062000)
typedef VkResult (VKAPI_PTR *create_vi_surface_fn)( VkInstance, const vi_surface_create_info *,
                                                    const VkAllocationCallbacks *, VkSurfaceKHR * );

static PFN_vkGetInstanceProcAddr p_vkGetInstanceProcAddr;

static void horizon_client_destroy( struct client_surface *client )
{
    TRACE( "%p\n", client );
    if (client->hwnd == vulkan_hwnd && !--vulkan_hwnd_surfaces) vulkan_hwnd = 0;
    horizon_video_release_window();
    update_gdi_on_top();
}

static void horizon_client_noop( struct client_surface *client )
{
}

static void horizon_client_present( struct client_surface *client, HDC hdc )
{
}

static const struct client_surface_funcs horizon_client_funcs =
{
    .destroy = horizon_client_destroy,
    .detach = horizon_client_noop,
    .update = horizon_client_noop,
    .present = horizon_client_present,
};

static VkResult horizon_vulkan_surface_create( HWND hwnd, BOOL raw, const struct vulkan_instance *instance,
                                               VkSurfaceKHR *handle, struct client_surface **client )
{
    vi_surface_create_info info = { VI_SURFACE_CREATE_INFO_NN };
    create_vi_surface_fn create;
    VkResult res;

    create = (create_vi_surface_fn)p_vkGetInstanceProcAddr( instance->host.instance, "vkCreateViSurfaceNN" );
    if (!create)
    {
        ERR( "no vkCreateViSurfaceNN\n" );
        return VK_ERROR_EXTENSION_NOT_PRESENT;
    }
    if (!(*client = client_surface_create( sizeof(struct client_surface), &horizon_client_funcs, hwnd )))
        return VK_ERROR_OUT_OF_HOST_MEMORY;
    info.window = horizon_video_take_window();
    res = create( instance->host.instance, &info, NULL, handle );
    ERR( "hwnd %p: vkCreateViSurfaceNN %d\n", hwnd, res );
    if (res)
    {
        client_surface_release( *client );
        *client = NULL;
    }
    else
    {
        if (vulkan_hwnd != hwnd) vulkan_hwnd_surfaces = 0;
        vulkan_hwnd = hwnd;
        vulkan_hwnd_surfaces++;
        update_gdi_on_top();
    }
    return res;
}

static VkBool32 horizon_get_physical_device_presentation_support( struct vulkan_physical_device *physical_device,
                                                                  uint32_t index )
{
    return VK_TRUE;
}

static void horizon_map_instance_extensions( struct vulkan_instance_extensions *extensions )
{
    /* vi_surface itself is added to the host instance in win32u */
    if (extensions->has_VK_KHR_win32_surface) extensions->has_VK_KHR_surface = 1;
    if (extensions->has_VK_KHR_surface) extensions->has_VK_KHR_win32_surface = 1;
}

static void horizon_map_device_extensions( struct vulkan_device_extensions *extensions )
{
}

static const struct vulkan_driver_funcs horizon_vulkan_funcs =
{
    .p_vulkan_surface_create = horizon_vulkan_surface_create,
    .p_get_physical_device_presentation_support = horizon_get_physical_device_presentation_support,
    .p_map_instance_extensions = horizon_map_instance_extensions,
    .p_map_device_extensions = horizon_map_device_extensions,
};

static UINT HORIZON_VulkanInit( UINT version, void *vulkan_handle, const struct vulkan_driver_funcs **driver_funcs )
{
    if (version != WINE_VULKAN_DRIVER_VERSION)
    {
        ERR( "version mismatch, win32u wants %u but driver has %u\n", version, WINE_VULKAN_DRIVER_VERSION );
        return STATUS_INVALID_PARAMETER;
    }
    if (!(p_vkGetInstanceProcAddr = dlsym( vulkan_handle, "vkGetInstanceProcAddr" )))
        return STATUS_NOT_SUPPORTED;
    *driver_funcs = &horizon_vulkan_funcs;
    return STATUS_SUCCESS;
}

/* win32u's egldrv does formats, contexts and pbuffers; only the window surface is ours.
 * One surface owns the screen at a time, as with Vulkan. */

static const struct egl_platform *gl_egl;
static const struct opengl_funcs *gl_funcs;
static struct opengl_driver_funcs horizon_gl_driver_funcs;
static const struct opengl_drawable_funcs horizon_gl_drawable_funcs;

static void horizon_gl_init_egl_platform( struct egl_platform *platform )
{
    /* type 0: win32u opens EGL_DEFAULT_DISPLAY */
    gl_egl = platform;
}

static void horizon_gl_drawable_destroy( struct opengl_drawable *base )
{
    TRACE( "%s\n", debugstr_opengl_drawable( base ) );
}

static void horizon_gl_drawable_flush( struct opengl_drawable *base, UINT flags )
{
    if (flags & GL_FLUSH_INTERVAL) gl_funcs->p_eglSwapInterval( gl_egl->display, abs( base->interval ) );
}

static BOOL horizon_gl_drawable_swap( struct opengl_drawable *base )
{
    if (!gl_funcs->p_eglSwapBuffers( gl_egl->display, base->surface ))
        WARN( "eglSwapBuffers failed: %#x\n", gl_funcs->p_eglGetError() );
    return TRUE;
}

static const struct opengl_drawable_funcs horizon_gl_drawable_funcs =
{
    .destroy = horizon_gl_drawable_destroy,
    .flush = horizon_gl_drawable_flush,
    .swap = horizon_gl_drawable_swap,
};

static BOOL horizon_gl_surface_create( HWND hwnd, BOOL raw, int format, struct opengl_drawable **drawable )
{
    struct opengl_drawable *previous = *drawable, *gl;
    struct client_surface *client;
    EGLConfig config;
    void *window;

    if (previous && previous->format == format) return TRUE;
    if (!gl_egl || !gl_egl->config_count || format < 1) return FALSE;
    config = gl_egl->configs[(format - 1) % gl_egl->config_count];

    /* the window's old surface has to give the screen back first */
    if (previous)
    {
        opengl_drawable_release( previous );
        *drawable = NULL;
    }
    /* take it before the client surface exists: its destroy gives it back */
    window = horizon_video_take_window();
    if (!(client = client_surface_create( sizeof(struct client_surface), &horizon_client_funcs, hwnd )))
    {
        horizon_video_release_window();
        return FALSE;
    }
    gl = opengl_drawable_create( sizeof(*gl), &horizon_gl_drawable_funcs, format, client );
    /* count it now: a failure below uncounts it in horizon_client_destroy */
    if (vulkan_hwnd != hwnd) vulkan_hwnd_surfaces = 0;
    vulkan_hwnd = hwnd;
    vulkan_hwnd_surfaces++;
    client_surface_release( client );
    if (!gl) return FALSE;
    gl->buffer_map[0] = GL_BACK_LEFT;
    gl->buffer_map[1] = GL_BACK_RIGHT;
    gl->buffer_map[GL_FRONT - GL_FRONT_LEFT] = GL_BACK;
    gl->buffer_map[GL_FRONT_AND_BACK - GL_FRONT_LEFT] = GL_BACK;

    if (!(gl->surface = gl_funcs->p_eglCreateWindowSurface( gl_egl->display, config, window, NULL )))
    {
        ERR( "hwnd %p format %d: eglCreateWindowSurface failed: %#x\n", hwnd, format, gl_funcs->p_eglGetError() );
        opengl_drawable_release( gl );  /* the client surface's destroy gives the window back */
        return FALSE;
    }
    update_gdi_on_top();
    ERR( "hwnd %p: GL window surface %p, format %d\n", hwnd, gl->surface, format );
    *drawable = gl;
    return TRUE;
}

static UINT HORIZON_OpenGLInit( UINT version, const struct opengl_funcs *opengl_funcs,
                                const struct opengl_driver_funcs **driver_funcs )
{
    if (version != WINE_OPENGL_DRIVER_VERSION)
    {
        ERR( "version mismatch, opengl32 wants %u but driver has %u\n", version, WINE_OPENGL_DRIVER_VERSION );
        return STATUS_INVALID_PARAMETER;
    }
    if (!opengl_funcs->egl_handle)
    {
        ERR( "no EGL: OpenGL unavailable\n" );
        return STATUS_NOT_SUPPORTED;
    }
    gl_funcs = opengl_funcs;
    horizon_gl_driver_funcs = **driver_funcs;
    horizon_gl_driver_funcs.p_init_egl_platform = horizon_gl_init_egl_platform;
    horizon_gl_driver_funcs.p_surface_create = horizon_gl_surface_create;
    *driver_funcs = &horizon_gl_driver_funcs;
    ERR( "OpenGL over EGL (OunceVK Zink)\n" );
    return STATUS_SUCCESS;
}

/* Called from message waits and peeks, without QS_DRIVER; waits wake every 16 ms for it. */
static pthread_mutex_t input_lock = PTHREAD_MUTEX_INITIALIZER;
static int input_buttons;

static BOOL HORIZON_ProcessEvents( DWORD mask )
{
    INPUT input = { .type = INPUT_MOUSE }, wheel_input = { .type = INPUT_MOUSE };
    unsigned short vks[32], text_vks[1], text_chars[1];
    int downs[32], x, y, buttons, moved, wheel = 0, keys, text, text_up = 0, i;
    int look, lx = 0, ly = 0;

    activate_if_unfocused();
    hz_update_zoom();
    hidpad_pump();
    if (horizon_chain_due())  /* it started another program and stayed: end it as ExitProcess does */
    {
        NtTerminateProcess( 0, 0 );
        NtTerminateProcess( GetCurrentProcess(), 0 );
    }
    /* Held until everything is sent, or two threads could deliver a key's up before its down.
     * trylock because sending can run hooks on other threads. */
    if (pthread_mutex_trylock( &input_lock )) return FALSE;
    moved = horizon_input_poll( &x, &y, &buttons );
    keys = horizon_input_keys( vks, downs, ARRAY_SIZE(vks), &wheel );
    text = horizon_input_text( text_vks, text_chars, &text_up );
    look = horizon_input_look( &lx, &ly );
    if (!moved && !keys && !wheel && !text && !look)
    {
        pthread_mutex_unlock( &input_lock );
        return FALSE;
    }
    /* driver input is in screen pixels, not SendInput's 0..65535 */
    input.mi.dx = x;
    input.mi.dy = y;
    input.mi.dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE;
    if ((buttons & 1) && !(input_buttons & 1)) input.mi.dwFlags |= MOUSEEVENTF_LEFTDOWN;
    if (!(buttons & 1) && (input_buttons & 1)) input.mi.dwFlags |= MOUSEEVENTF_LEFTUP;
    if ((buttons & 2) && !(input_buttons & 2)) input.mi.dwFlags |= MOUSEEVENTF_RIGHTDOWN;
    if (!(buttons & 2) && (input_buttons & 2)) input.mi.dwFlags |= MOUSEEVENTF_RIGHTUP;
    if (input.mi.dwFlags & (MOUSEEVENTF_LEFTDOWN | MOUSEEVENTF_LEFTUP | MOUSEEVENTF_RIGHTDOWN | MOUSEEVENTF_RIGHTUP))
        TRACE( "pointer %d,%d buttons %#x\n", x, y, buttons );
    if (input.mi.dwFlags & MOUSEEVENTF_LEFTDOWN)
    {
        static int clicks;
        HWND hwnd = activate_hwnd;
        GUITHREADINFO info = { .cbSize = sizeof(info) };

        if (hwnd && clicks++ < 3 && NtUserGetGUIThreadInfo( NtUserGetWindowThread( hwnd, NULL ), &info ))
            ERR( "click %d at %d,%d: hwnd %p, foreground %p, active %p, focus %p, capture %p\n", clicks, x, y,
                 hwnd, NtUserGetForegroundWindow(), info.hwndActive, info.hwndFocus, info.hwndCapture );
    }
    input_buttons = buttons;
    if (horizon_input_kbm_game())  /* a click must not throw the camera to the arrow */
    {
        input.mi.dwFlags &= ~(MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE);
        input.mi.dx = input.mi.dy = 0;
        if (!input.mi.dwFlags) moved = 0;
    }
    if (moved) NtUserSendHardwareInput( 0, 0, &input, 0 );
    if (look)
    {
        INPUT rel = { .type = INPUT_MOUSE };
        rel.mi.dx = lx;
        rel.mi.dy = ly;
        rel.mi.dwFlags = MOUSEEVENTF_MOVE;
        NtUserSendHardwareInput( 0, 0, &rel, 0 );
    }
    if (wheel)
    {
        wheel_input.mi.dwFlags = MOUSEEVENTF_WHEEL;
        wheel_input.mi.mouseData = wheel * WHEEL_DELTA;
        NtUserSendHardwareInput( 0, 0, &wheel_input, 0 );
    }
    for (i = 0; i < keys; i++)
    {
        INPUT key = { .type = INPUT_KEYBOARD };
        BYTE vk = vks[i];

        key.ki.wVk = vk;
        key.ki.wScan = NtUserMapVirtualKeyEx( vk, MAPVK_VK_TO_VSC, NtUserGetKeyboardLayout( 0 ) );
        if (!downs[i]) key.ki.dwFlags |= KEYEVENTF_KEYUP;
        if (vk >= VK_PRIOR && vk <= VK_DOWN) key.ki.dwFlags |= KEYEVENTF_EXTENDEDKEY;
        TRACE( "key %#x %s\n", vk, downs[i] ? "down" : "up" );
        NtUserSendHardwareInput( 0, 0, &key, 0 );
    }
    /* the console keyboard's text, each key pressed and released */
    /* DirectInput goes by scan code and VK_PACKET has none, so type real keys when the layout has them. */
    for (i = 0; i < text; i++)
    {
        INPUT key = { .type = INPUT_KEYBOARD }, shift = { .type = INPUT_KEYBOARD };
        HKL layout = NtUserGetKeyboardLayout( 0 );
        WORD scan = text_vks[i] ? text_vks[i] : NtUserVkKeyScanEx( text_chars[i], layout );
        BOOL shifted = FALSE;

        if (text_vks[i] || (scan != 0xffff && !(scan & 0x600)))  /* 0x600: Ctrl/Alt needed, not typed here */
        {
            key.ki.wVk = scan & 0xff;
            key.ki.wScan = NtUserMapVirtualKeyEx( key.ki.wVk, MAPVK_VK_TO_VSC, layout );
            shifted = !text_vks[i] && (scan & 0x100);
        }
        else
        {
            key.ki.wScan = text_chars[i];
            key.ki.dwFlags = KEYEVENTF_UNICODE;
        }
        /* one event per call, so each is held over frames */
        shift.ki.wVk = VK_SHIFT;
        shift.ki.wScan = NtUserMapVirtualKeyEx( VK_SHIFT, MAPVK_VK_TO_VSC, layout );
        if (!text_up)
        {
            if (shifted) NtUserSendHardwareInput( 0, 0, &shift, 0 );
            NtUserSendHardwareInput( 0, 0, &key, 0 );
        }
        else
        {
            key.ki.dwFlags |= KEYEVENTF_KEYUP;
            NtUserSendHardwareInput( 0, 0, &key, 0 );
            if (shifted)
            {
                shift.ki.dwFlags = KEYEVENTF_KEYUP;
                NtUserSendHardwareInput( 0, 0, &shift, 0 );
            }
        }
        TRACE( "text key %#x char %#x %s\n", key.ki.wVk, text_chars[i], text_up ? "up" : "down" );
    }
    pthread_mutex_unlock( &input_lock );
    return TRUE;
}

static const struct user_driver_funcs horizon_driver =
{
    .pChangeDisplaySettings = HORIZON_ChangeDisplaySettings,
    .pUpdateDisplayDevices = HORIZON_UpdateDisplayDevices,
    .pCreateDesktop = HORIZON_CreateDesktop,
    .pCreateWindow = HORIZON_CreateWindow,
    .pDestroyWindow = HORIZON_DestroyWindow,
    .pCreateWindowSurface = HORIZON_CreateWindowSurface,
    .pWindowPosChanged = HORIZON_WindowPosChanged,
    .pActivateWindow = HORIZON_ActivateWindow,
    .pVulkanInit = HORIZON_VulkanInit,
    .pOpenGLInit = HORIZON_OpenGLInit,
    .pProcessEvents = HORIZON_ProcessEvents,
};

void horizon_drv_init(void)
{
    horizon_video_size( &screen_width, &screen_height );
    ERR( "horizon display driver: %dx%d\n", screen_width, screen_height );
    __wine_set_user_driver( &horizon_driver, WINE_GDI_DRIVER_VERSION );
}
