#pragma once

#include "core/session/game_session.h"
#include "core/resources/game_path.h"
#include "core/resources/package.h"
#include "media/media.h"
#include <fstream>
#include <stdexcept>

namespace pal4::portable {
std::vector<std::uint8_t> ReadChapterScript(const ChapterHost&,std::string_view member);
// Normal entry, save restore and return from battle/shop must all run the
// original initializer against the same live globals and music owner.
inline void RestoreChapterSceneMusic(ChapterHost& host,const MusicBookmark& resume={}) {
    if (!host.arena || !host.game_media)
        throw std::logic_error("scene music requires an arena and media owner");
    const auto& scene=host.arena->description;
    host.game_media->RestoreSceneMusic(scene.world,scene.scene,host.game_globals,ReadChapterScript(host,"music.csb"),resume);
}
} // namespace pal4::portable
