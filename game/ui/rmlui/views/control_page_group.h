#pragma once
#include <span>
#include <array>
namespace pal4::portable { class ControlPageView; }
namespace pal4::rmlui {
bool TryCombatRailBounds(portable::ControlPageView&,std::array<float,3>&);
// All pages must share a context. Lists with repeat callbacks use the individual draw path.
bool DrawSimplePagesTogether(std::span<portable::ControlPageView* const> pages,float elapsed);
}
