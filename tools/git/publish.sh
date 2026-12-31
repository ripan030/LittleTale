#!/bin/sh
# git publish "message": adds one commit to master holding develop's files
# without docs/. However many commits develop has had, they go in as one. Pushed
# commits are not touched; one made earlier but not yet pushed is replaced.
# It does not push.
set -e
fail() { echo "publish: $1" >&2; exit 1; }
[ -n "$1" ] || fail 'give a message: git publish "What changed"'
! git worktree list --porcelain | grep -qx 'branch refs/heads/master' ||
    fail "switch away from master first: git checkout develop"
[ -z "$(git status --porcelain --untracked-files=no)" ] || fail "commit your changes first"

parent=$(git rev-parse -q --verify refs/remotes/origin/master || git rev-parse refs/heads/master)

index=$(git rev-parse --git-common-dir)/publish.index
trap 'rm -f "$index"' EXIT
GIT_INDEX_FILE=$index git read-tree refs/heads/develop
GIT_INDEX_FILE=$index git rm -r -q -f --cached --ignore-unmatch docs
tree=$(GIT_INDEX_FILE=$index git write-tree)
[ "$tree" != "$(git rev-parse "$parent^{tree}")" ] || { echo "publish: nothing new"; exit 0; }

commit=$(printf '%s\n\nSigned-off-by: %s <%s>\n' "$1" "$(git config user.name)" \
    "$(git config user.email)" | git commit-tree "$tree" -p "$parent")
git update-ref refs/heads/master "$commit"
echo "publish: master is ready. Push it with: git push origin master"
