#!/usr/bin/env sh
# research-history-protocol: 2
#
# Phase 5.2, made fail-closed in phase 5.3B: protects the research layer
# (data/history/research) against silent overwrites. Extracts the research files
# of a baseline commit and of the candidate commit and lets aeternum_validate
# compare them (--research-diff): a claim or census record may not be deleted,
# have its history rewritten or change without a new revision.
#
#   scripts/check_research_history.sh --event pull_request --candidate SHA --base SHA --validator PATH
#   scripts/check_research_history.sh --event push --candidate SHA --after SHA --before SHA
#       --forced true|false --created true|false --deleted true|false
#       --ref REF --default-branch NAME --validator PATH
#   scripts/check_research_history.sh --event workflow_dispatch --candidate SHA --base SHA --validator PATH
#       (phase 5.3C: --base is the required input base_sha of a manual run; it
#       must be a full commit id, an ancestor of the candidate and not the candidate)
#
# Fail-closed: every situation where the comparison cannot be made exactly is a
# failure, never a skip. There is no bypass: the script reads no environment
# variable and has no "skip" option. The first protected baseline is set by the
# bootstrap procedure (docs/development/RESEARCH_HISTORY_CI.md), not here.
#
# Exit codes: 0 compared, no violation; 1 violations of the history rules;
#             2 comparison impossible (refs, baseline, clone, validator); 64 usage.
set -eu

fail() {
    echo "research history: FAIL-CLOSED: $*" >&2
    echo "::error title=research.history_unverifiable::$*"
    exit 2
}
usage() {
    echo "research history: usage: $*" >&2
    exit 64
}

event='' candidate='' base='' before='' after='' forced='' created='' deleted='' ref='' default_branch='' validator=''
while [ $# -gt 0 ]; do
    [ $# -ge 2 ] || usage "option $1 needs a value"
    case "$1" in
        --event) event=$2 ;;
        --candidate) candidate=$2 ;;
        --base) base=$2 ;;
        --before) before=$2 ;;
        --after) after=$2 ;;
        --forced) forced=$2 ;;
        --created) created=$2 ;;
        --deleted) deleted=$2 ;;
        --ref) ref=$2 ;;
        --default-branch) default_branch=$2 ;;
        --validator) validator=$2 ;;
        *) usage "unknown option $1" ;;
    esac
    shift 2
done
[ -n "$event" ] || usage "--event is required"
[ -n "$candidate" ] || usage "--candidate is required"
[ -n "$validator" ] || usage "--validator is required"

zero=0000000000000000000000000000000000000000
is_sha() {
    case "$1" in
        *[!0-9a-f]*) return 1 ;;
    esac
    [ ${#1} -eq 40 ]
}
have_commit() { git cat-file -e "$1^{commit}" 2>/dev/null; }
# A commit missing from the clone is fetched by id; if it still is not there, fail.
need_commit() {
    is_sha "$2" || fail "$1 '$2' is not a full commit id"
    if ! have_commit "$2"; then
        echo "research history: $1 $2 not in the clone, fetching it"
        git fetch --no-tags --quiet origin "$2" 2>/dev/null || fail "$1 $2 cannot be fetched from origin"
        have_commit "$2" || fail "$1 $2 is not a commit"
    fi
}
is_true() {
    case "$1" in
        true) return 0 ;;
        false | '') return 1 ;;
        *) fail "flag value '$1' is neither true nor false" ;;
    esac
}

git rev-parse --is-inside-work-tree >/dev/null 2>&1 || fail "not inside a git work tree"
[ "$(git rev-parse --is-shallow-repository)" = false ] || fail "shallow clone: the history cannot be verified (checkout with fetch-depth: 0)"
[ -f "$validator" ] && [ -x "$validator" ] || fail "validator '$validator' is not an executable file"
need_commit candidate "$candidate"
head=$(git rev-parse HEAD) || fail "HEAD cannot be read"
[ "$head" = "$candidate" ] || fail "the checked-out commit $head is not the candidate $candidate"

case "$event" in
    pull_request)
        need_commit base "$base"
        git merge-base --is-ancestor "$base" "$candidate" ||
            fail "the pull request does not contain the current target $base: update it (merge or rebase) and push again"
        baseline=$base
        ;;
    push)
        if is_true "$deleted"; then fail "a branch deletion has no candidate to verify"; fi
        if is_true "$forced"; then fail "forced push: rewritten history is rejected (restore the previous history or open a pull request)"; fi
        [ "$after" = "$candidate" ] || fail "event 'after' ($after) is not the candidate ($candidate)"
        if [ "$before" = "$zero" ] || is_true "$created"; then
            [ -n "$default_branch" ] || fail "--default-branch is required for a new ref"
            [ "$ref" != "refs/heads/$default_branch" ] ||
                fail "the default branch was created from nothing: this needs the bootstrap procedure, not CI"
            git fetch --no-tags --quiet origin "refs/heads/$default_branch" 2>/dev/null ||
                fail "the default branch '$default_branch' cannot be fetched"
            tip=$(git rev-parse FETCH_HEAD) || fail "the default branch '$default_branch' cannot be resolved"
            baseline=$(git merge-base "$tip" "$candidate") ||
                fail "the new ref $ref has no common history with '$default_branch'"
            echo "research history: new ref $ref, baseline = merge-base with $default_branch ($baseline)"
        else
            need_commit before "$before"
            git merge-base --is-ancestor "$before" "$candidate" ||
                fail "$before is not an ancestor of $candidate: the history was rewritten"
            baseline=$before
        fi
        ;;
    workflow_dispatch)
        [ -n "$base" ] || fail "a manual run needs the input base_sha"
        need_commit base_sha "$base"
        [ "$base" != "$candidate" ] || fail "base_sha is the candidate itself: nothing would be compared"
        git merge-base --is-ancestor "$base" "$candidate" ||
            fail "base_sha $base is not an ancestor of the candidate $candidate"
        baseline=$base
        ;;
    *)
        fail "event '$event' has no defined baseline (only pull_request, push and workflow_dispatch are verified)"
        ;;
esac

work=$(mktemp -d) || fail "cannot create a temporary directory"
trap 'rm -rf "$work"' EXIT
extract() { # commit target-dir
    mkdir "$2" || fail "cannot create $2"
    git ls-tree --name-only "$1" data/history/research/ >"$work/list" || fail "cannot list the research files of $1"
    while IFS= read -r file; do
        case "$file" in
            *.json) git show "$1:$file" >"$2/${file##*/}" || fail "cannot read $file at $1" ;;
        esac
    done <"$work/list"
}
extract "$baseline" "$work/base"
extract "$candidate" "$work/candidate"

echo "research history: comparing $baseline (baseline) with $candidate (candidate)"
status=0
"$validator" --research-diff "$work/base" "$work/candidate" --github || status=$?
case "$status" in
    0) exit 0 ;;
    1)
        echo "research history: violations of the history rules" >&2
        exit 1
        ;;
    *) fail "the validator ended with status $status" ;;
esac
