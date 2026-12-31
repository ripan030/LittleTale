#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "avatar/avatar_store.h"

namespace littletales::avatar {

// One folder for each child, under `root`/children. Use it from one thread; the
// path methods may be called from any.
class FileAvatarStore final : public IAvatarStore {
public:
    explicit FileAvatarStore(std::string root) : root_(std::move(root)) {}

    ChildRecord load(ChildId child) const override;
    bool setPhoto(ChildId child, const std::string& sourcePath, std::string& error) override;
    bool setFrame(ChildId child, const Frame& frame) override;
    std::string photoPath(ChildId child) const override;
    std::string avatarPath(ChildId child, const std::string& style) const override;
    std::string pendingPath(ChildId child, const std::string& style) override;
    bool keepAvatar(ChildId child, const std::string& style,
                    const std::string& pendingPath) override;
    bool setChoice(ChildId child, const std::string& chosen, bool declined) override;
    void removeChild(ChildId child) override;
    void removeAll() override;
    void removeOrphans(const std::vector<ChildId>& live) override;

private:
    std::string childDir(ChildId child) const;
    bool save(ChildId child, const ChildRecord& record) const;

    const std::string root_;
    std::uint64_t pending_ = 0;  // Makes each pending file's name new
};

}  // namespace littletales::avatar
