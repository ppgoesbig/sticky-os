// Fork: the screens' typeface is Inter 4.1 (rsms/inter, SIL Open Font
// Licence 1.1: Inter-OFL.txt), in place of FreeSans. The code still names
// its fonts as upstream does (FreeSans12pt7b, FreeSans12ptExt), so upstream's
// changes merge as they are; these point each name at Inter's font for that
// size (make.sh). Build with -DSTICKY_FREESANS for FreeSans again.
#pragma once
#include "Inter9pt.h"
#include "Inter12pt.h"
#include "Inter18pt.h"
#include "InterBold9pt.h"
#include "InterBold12pt.h"
#include "InterBold18pt.h"
#include "InterBold24pt.h"

#define FreeSans9pt7b Inter9pt7b
#define FreeSans12pt7b Inter12pt7b
#define FreeSans18pt7b Inter18pt7b
#define FreeSansBold9pt7b InterBold9pt7b
#define FreeSansBold12pt7b InterBold12pt7b
#define FreeSansBold18pt7b InterBold18pt7b
#define FreeSansBold24pt7b InterBold24pt7b
#define FreeSans9ptExt Inter9ptExt
#define FreeSans12ptExt Inter12ptExt
#define FreeSans18ptExt Inter18ptExt
#define FreeSansBold9ptExt InterBold9ptExt
#define FreeSansBold12ptExt InterBold12ptExt
#define FreeSansBold18ptExt InterBold18ptExt
#define FreeSansBold24ptExt InterBold24ptExt
