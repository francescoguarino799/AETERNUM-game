#!/usr/bin/env sh
# Phase 5.3B: chooses whose verification logic checks the research history.
#
#   scripts/ci/select_research_checker.sh TRUSTED_DIR TRUSTED_SHA BOOTSTRAP_FILE
#
# TRUSTED_DIR is a checkout of TRUSTED_SHA, the commit the candidate is compared
# with (pull request: the target commit; push: the previous tip). Its own
# check_research_history.sh and validator are used, so a change cannot weaken the
# check that judges it. Prints "trusted".
#
# Bootstrap: while the trusted commit predates the protocol (no marker
# "research-history-protocol: 2"), the candidate's logic is used only if the
# trusted commit is listed in BOOTSTRAP_FILE, an owner-approved list
# (docs/development/RESEARCH_HISTORY_CI.md §4). Prints "bootstrap".
# Only the choice goes to stdout; messages go to stderr.
# Anything else fails. Exit codes: 0 chosen, 2 refused, 64 usage.
set -eu

[ $# -eq 3 ] || {
    echo "usage: select_research_checker.sh TRUSTED_DIR TRUSTED_SHA BOOTSTRAP_FILE" >&2
    exit 64
}
trusted_dir=$1 trusted_sha=$2 bootstrap=$3

refuse() {
    echo "research history: FAIL-CLOSED: $*" >&2
    echo "::error title=research.history_untrusted::$*"
    exit 2
}

case "$trusted_sha" in
    *[!0-9a-f]* | '') refuse "trusted commit '$trusted_sha' is not a commit id" ;;
esac
[ ${#trusted_sha} -eq 40 ] || refuse "trusted commit '$trusted_sha' is not a full commit id"
[ -d "$trusted_dir" ] || refuse "no checkout of the trusted commit at '$trusted_dir'"

if grep -q '^# research-history-protocol: 2$' "$trusted_dir/scripts/check_research_history.sh" 2>/dev/null; then
    echo trusted
    exit 0
fi
[ -f "$bootstrap" ] || refuse "the trusted commit $trusted_sha has no protocol 2 and there is no bootstrap list"
# Lines: "<40-hex sha> approved <date> by <who>: <why>"; '#' starts a comment.
# A line that is not "approved" (proposed, pending) does not count.
if grep -v '^#' "$bootstrap" | grep -q "^$trusted_sha approved "; then
    echo "research history: bootstrap baseline $trusted_sha (approved in $bootstrap): using the candidate's logic" >&2
    echo bootstrap
    exit 0
fi
if grep -v '^#' "$bootstrap" | grep -q "^$trusted_sha "; then
    refuse "the bootstrap baseline $trusted_sha is listed but not approved"
fi
refuse "the trusted commit $trusted_sha has no protocol 2 and is not an approved bootstrap baseline"
