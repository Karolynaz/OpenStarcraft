// Read-only probe for audit_animations.py. No game assets are exported to disk.
#include "original_archive.h"
#include "bwgame.h"
#include <iostream>

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    auto files = data_loading::data_files_directory(argv[1]);
    global_state st;
    global_init(st, files, false);
    std::cout << "native " << st.iscript.scripts.size() << " " << st.grps.size()-1 << "\n";
    for (const auto& im : st.image_types.vec) {
        auto id = size_t(im.id);
        auto grp = st.image_grp.at(id);
        auto it = st.iscript.scripts.find(im.iscript_id);
        bool init = it != st.iscript.scripts.end() && !it->second.animation_pc.empty()
                    && it->second.animation_pc[0];
        std::cout << "image " << id << " " << im.modifier << " " << im.iscript_id
                  << " " << init << " " << (grp ? grp->frames.size() : 0) << "\n";
    }
    const char* names[] = {"Patch_rt", "BrooDat", "StarDat"};
    int index = 0;
    for (auto& archive : files.mpqs) {
        auto name = names[index++];
        if (!archive.mpq.file_exists("scripts/iscript.bin")) continue;
        a_vector<uint8_t> bytes;
        archive(bytes, "scripts/iscript.bin");
        std::cout << "script " << name << " " << bytes.size() << "\n";
        std::cout.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    }
}
