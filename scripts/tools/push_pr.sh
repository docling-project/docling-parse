#!/bin/sh
set -eu

usage() {
    printf 'Usage: sh %s owner[/repository]:branch\n' "$0" >&2
    exit 2
}

[ "$#" -eq 1 ] || usage
FORK=${1%%:*}
PR_BRANCH=${1#*:}

[ "$FORK" != "$1" ] || usage
FORK_OWNER=${FORK%%/*}
# Forks made before the repository was renamed keep the name docling-parse.
FORK_REPO=docling-pdf
[ "$FORK_OWNER" = "$FORK" ] || FORK_REPO=${FORK#*/}
case "$FORK_OWNER" in
    ''|*[!a-zA-Z0-9-]*) usage ;;
esac
case "$FORK_REPO" in
    ''|*[!a-zA-Z0-9._-]*) usage ;;
esac
git check-ref-format "refs/heads/$PR_BRANCH" || usage
FORK_URL="git@github.com:$FORK_OWNER/$FORK_REPO.git"

git push "$FORK_URL" "HEAD:refs/heads/$PR_BRANCH"
