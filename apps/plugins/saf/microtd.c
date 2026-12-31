/* microTD (drummyfish, CC0) as a Rockbox plugin via the SAF frontend. */
#define SAF_PLATFORM_ROCKBOX 1
#include "plugin.h"
#include "utd.h"

#define SAFRB_HINT "A=build/pick"
#define SAFRB_HELP "microTD tower defense.", "", \
  "Move the cursor with", "the arrows.", "", \
  SAFRB_KEY_A ": build a tower,", "upgrade or confirm.", \
  SAFRB_B, "(cancel, scroll map).", \
  SAFRB_C ".", "", SAFRB_MENU_KEY
#define SAFRB_ABOUT "microTD", "by drummyfish", "(Miloslav Ciz),", "CC0 1.0.", \
  "codeberg.org/", "drummyfish/SAF"

#include "saf_main.h"
