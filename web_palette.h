#ifndef SUITEOSD_WEB_PALETTE_H
#define SUITEOSD_WEB_PALETTE_H
#include <cstdint>
namespace suiteosd {
constexpr uint32_t webBackground=0xFF080B1B, webSurface=0xFF0D1323,
 webCard=0xFF101626, webCardAlt=0xFF151D2D, webFocus=0xFF7DD3FC,
 webPrimary=0xFF2563EB, webText=0xFFF8FAFC, webMuted=0xFF94A3B8,
 webLine=0xFF303A4D, webLogo=0xFFF8FAFC, webProgress=0xFF38BDF8,
 webSelection=0xFF243247, webHeader=0xFF020617;
// 10 December approved TV design. Opt-in only for redesigned views.
constexpr uint32_t tvBackground=0xFF03132F, tvSurface=0xFF082652,
 tvCard=0xFF063B81, tvFocus=0xFF00D9FF, tvMeta=0xFF9ADAF2,
 tvSelection=0xFF075BB8, tvRed=0xFFFF414D, tvGreen=0xFF00D76B,
 tvYellow=0xFFFFDA28, tvBlue=0xFF008CFF;
}
#endif
