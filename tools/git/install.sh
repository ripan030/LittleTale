#!/bin/sh
# Run once in a fresh clone: installs the pre-push hook and "git publish".
# They are copied into .git, so they work on every branch.
set -e
here=$(dirname "$0")
git_dir=$(git rev-parse --git-common-dir)
cp "$here/pre-push" "$git_dir/hooks/pre-push"
chmod +x "$git_dir/hooks/pre-push"
cp "$here/publish.sh" "$git_dir/publish.sh"
git config alias.publish '!sh "$(git rev-parse --git-common-dir)/publish.sh"'
