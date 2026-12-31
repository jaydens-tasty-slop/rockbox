/* The size of the picture the small3dlib demos draw. Released under CC0. */
#if defined(HAVE_TOUCHSCREEN) && defined(HAVE_MODERN_PLUGINS)
#define S3LRB_TOUCH             /* demo_touch.h, on lib/ui */
#define S3LRB_W (LCD_WIDTH / 2)
#define S3LRB_H (LCD_HEIGHT / 2)
#else
#define S3LRB_W 128
#define S3LRB_H 128
#endif
