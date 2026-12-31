#pragma once

#include <string>
#include <vector>

#include "avatar/types.h"

namespace littletales::avatar {

// Keeps photos, avatars and choices. A style ID is used in file names, so it
// may hold only a-z, 0-9, '-' and '_'.
class IAvatarStore {
public:
    virtual ~IAvatarStore() = default;

    virtual ChildRecord load(ChildId child) const = 0;

    // Copies the file as it is, and forgets all that was made from an earlier one
    virtual bool setPhoto(ChildId child, const std::string& sourcePath, std::string& error) = 0;
    // Keeps the frame and drops the avatars made with the earlier one. The
    // choice stays, to apply again when its avatar is made.
    virtual bool setFrame(ChildId child, const Frame& frame) = 0;
    // Empty without a photo
    virtual std::string photoPath(ChildId child) const = 0;
    // Where a finished avatar is, or would be
    virtual std::string avatarPath(ChildId child, const std::string& style) const = 0;
    // A new place for a style to write to. It ends in ".png".
    virtual std::string pendingPath(ChildId child, const std::string& style) = 0;
    // Moves a written file into place and records it
    virtual bool keepAvatar(ChildId child, const std::string& style,
                            const std::string& pendingPath) = 0;
    virtual bool setChoice(ChildId child, const std::string& chosen, bool declined) = 0;

    virtual void removeChild(ChildId child) = 0;
    virtual void removeAll() = 0;
    // Removes every child not in `live`
    virtual void removeOrphans(const std::vector<ChildId>& live) = 0;
};

}  // namespace littletales::avatar
