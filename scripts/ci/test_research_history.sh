#!/usr/bin/env sh
# Phase 5.3B: adversarial tests of the fail-closed research-history check.
#
#   TEST_SHELL=dash scripts/ci/test_research_history.sh VALIDATOR
#
# Builds throw-away git repositories under a temporary directory (never the
# repository it lives in), with tiny SYNTHETIC research files, and runs
# scripts/check_research_history.sh and scripts/ci/select_research_checker.sh
# against each case. Every case checks the exit code, not only the message.
# TEST_SHELL: the shell that runs the scripts under test (default: sh).
# Exit codes: 0 every case passed, 1 a case failed, 64 usage.
set -u

[ $# -eq 1 ] || {
    echo "usage: test_research_history.sh VALIDATOR" >&2
    exit 64
}
here=$(cd "$(dirname "$0")/../.." && pwd)
check="$here/scripts/check_research_history.sh"
selector="$here/scripts/ci/select_research_checker.sh"
case "$1" in
    /*) validator=$1 ;;
    *) validator="$PWD/$1" ;;
esac
shell=${TEST_SHELL:-sh}

root=$(mktemp -d)
trap 'rm -rf "$root"' EXIT
# Isolate git from the user's configuration (hooks, signing, line endings).
mkdir "$root/home"
HOME="$root/home"
GIT_CONFIG_NOSYSTEM=1
GIT_AUTHOR_NAME=fixture GIT_AUTHOR_EMAIL=fixture@example.invalid
GIT_COMMITTER_NAME=fixture GIT_COMMITTER_EMAIL=fixture@example.invalid
GIT_AUTHOR_DATE='2026-12-17T00:00:00Z' GIT_COMMITTER_DATE='2026-12-17T00:00:00Z'
export HOME GIT_CONFIG_NOSYSTEM GIT_AUTHOR_NAME GIT_AUTHOR_EMAIL GIT_COMMITTER_NAME GIT_COMMITTER_EMAIL GIT_AUTHOR_DATE GIT_COMMITTER_DATE
zero=0000000000000000000000000000000000000000

# --- synthetic research files ------------------------------------------------
history() { # revision -> history entries 1..revision
    printf '{"revision":1,"from":"draft","to":"draft","by":"github:fixture","at":"2026-12-01","note":"synthetic: created"}'
    printf ',{"revision":2,"from":"draft","to":"researching","by":"github:fixture","at":"2026-12-02","note":"synthetic: research"}'
    r=3
    while [ "$r" -le "$1" ]; do
        printf ',{"revision":%s,"from":"researching","to":"researching","by":"github:fixture","at":"2026-12-03","note":"synthetic: revised"}' "$r"
        r=$((r + 1))
    done
}
claim() { # id revision summary page [history-override]
    h=${5:-$(history "$2")}
    printf '{"id":"synthetic.%s","subject":"synthetic.org","information_type":"existence","summary":"SYNTHETIC %s",' "$1" "$3"
    printf '"category":"reconstruction","period":{"from":"1400","to":"1500","precision":"year"},'
    printf '"sources":[{"source":"test_src","locator":{"page":"%s"}}],"confidence":{"overall":"medium"},' "$4"
    printf '"status":"researching","revision":%s,"history":[%s]}' "$2" "$h"
}
research() { # claims... -> one research file (each argument is a claim object)
    # shellcheck disable=SC2016 # "$comment" is a JSON key, not a shell variable
    printf '{"$comment":"SYNTHETIC test data of test_research_history.sh","schema":"aeternum-research/1","region":"synthetic",'
    printf '"entities":[{"id":"synthetic.org","kind":"political_organization","description":"synthetic",'
    printf '"names":[{"form":"Synthetic org","type":"game_convention","rationale":"synthetic"}]}],"claims":['
    sep=''
    for c in "$@"; do
        printf '%s%s' "$sep" "$c"
        sep=','
    done
    printf ']}\n'
}

A=$(claim a 2 "claim a" 1)
B=$(claim b 2 "claim b" 2)
C=$(claim c 2 "claim c" 3)
D=$(claim d 2 "claim d" 4)

up="$root/up"
git init -q -b main "$up"
put() { # content -> commit on the current branch of the upstream
    mkdir -p "$up/data/history/research"
    printf '%s' "$1" >"$up/data/history/research/synthetic.json"
    git -C "$up" add -A
    git -C "$up" commit -q -m "$2"
    git -C "$up" rev-parse HEAD
}
branch() { git -C "$up" checkout -q -b "$1" "$2"; }

base=$(put "$(research "$A" "$B")" "base")
l1=$(branch lin "$base" && put "$(research "$A" "$B" "$C")" "add c")
l2=$(put "$(research "$A" "$B" "$C" "$D")" "add d")
p1=$(branch pr "$base" && put "$(research "$A" "$B" "$(claim e 2 "claim e" 5)")" "add e")
del=$(branch del "$base" && put "$(research "$A")" "delete b")
silent=$(branch silent "$base" && put "$(research "$(claim a 2 "claim a, rewritten" 1)" "$B")" "rewrite a")
revised=$(branch revised "$base" && put "$(research "$(claim a 3 "claim a, revised" 1)" "$B")" "revise a")
source=$(branch source "$base" && put "$(research "$(claim a 2 "claim a" 99)" "$B")" "change source of a")
hist1='{"revision":1,"from":"draft","to":"draft","by":"github:fixture","at":"2026-12-01","note":"synthetic: created"}'
nohistory=$(branch nohistory "$base" && put "$(research "$(claim a 3 "claim a, revised" 1 "$hist1")" "$B")" "drop history of a")
reorder=$(branch reorder "$base" && put "$(research "$B" "$A")" "reorder")
format=$(branch format "$base" && put "$(research "$A" "$B" | sed 's/,"/,\n  "/g' | sed 's/$/\r/')" "reformat with CRLF")
git -C "$up" checkout -q --orphan orphan
orphan=$(put "$(research "$A" "$B")" "unrelated history")
git -C "$up" checkout -q main
tree=$(git -C "$up" rev-parse "$base^{tree}")

top=$(git -C "$up" rev-parse --show-toplevel)
case "$top" in
    /*) url="file://$top" ;;
    *) url="file:///$top" ;;
esac

n=0
clone() { # ref [git-clone options...] -> sets w: a fresh clone checked out at ref
    n=$((n + 1))
    w="$root/w$n"
    ref=$1
    shift
    git clone -q "$@" "$url" "$w" && git -C "$w" checkout -q --detach "$ref"
}

passed=0 failed=0
expect() { # name wanted-exit dir command...
    name=$1 want=$2 dir=$3
    shift 3
    (cd "$dir" && "$@") >"$root/out" 2>&1
    got=$?
    if [ "$got" -eq "$want" ]; then
        passed=$((passed + 1))
        echo "ok    $name (exit $got)"
    else
        failed=$((failed + 1))
        echo "FAIL  $name: expected exit $want, got $got"
        sed 's/^/      | /' "$root/out"
    fi
}
push() { # name wanted-exit candidate before [extra options...]
    name=$1 want=$2 cand=$3 bef=$4
    shift 4
    if ! clone "$cand"; then
        failed=$((failed + 1))
        echo "FAIL  $name: clone"
        return
    fi
    expect "$name" "$want" "$w" "$shell" "$check" --event push --candidate "$cand" --after "$cand" --before "$bef" \
        --forced false --created false --deleted false --ref refs/heads/main --default-branch main --validator "$validator" "$@"
}
pull() { # name wanted-exit candidate base
    if ! clone "$3"; then
        failed=$((failed + 1))
        echo "FAIL  $1: clone"
        return
    fi
    expect "$1" "$2" "$w" "$shell" "$check" --event pull_request --candidate "$3" --base "$4" --validator "$validator"
}

fake="$root/fake_validator"
printf '#!/bin/sh\nexit 3\n' >"$fake"
chmod +x "$fake"

echo "research history: adversarial cases (shell: $shell)"
push "01 linear push" 0 "$l2" "$l1"
pull "02 pull request" 0 "$p1" "$base"
push "03 push of several commits, before recoverable" 0 "$l2" "$base"
push "04 before missing everywhere" 2 "$l2" 1111111111111111111111111111111111111111
clone "$l2"
expect "05 after is not the candidate" 2 "$w" "$shell" "$check" --event push --candidate "$l2" --after "$l1" --before "$l1" \
    --forced false --created false --deleted false --ref refs/heads/main --default-branch main --validator "$validator"
clone "$p1"
expect "06 new branch, merge-base with main" 0 "$w" "$shell" "$check" --event push --candidate "$p1" --after "$p1" --before "$zero" \
    --forced false --created true --deleted false --ref refs/heads/feature --default-branch main --validator "$validator"
clone "$orphan"
expect "07 new branch without common history" 2 "$w" "$shell" "$check" --event push --candidate "$orphan" --after "$orphan" \
    --before "$zero" --forced false --created true --deleted false --ref refs/heads/orphan --default-branch main --validator "$validator"
push "08 forced push" 2 "$l2" "$l1" --forced true
push "09 history rewritten, before present, forced=false" 2 "$l2" "$p1"
clone "$l2" --single-branch --branch lin
expect "09b before only on origin: fetched, then refused" 2 "$w" "$shell" "$check" --event push --candidate "$l2" --after "$l2" \
    --before "$p1" --forced false --created false --deleted false --ref refs/heads/lin --default-branch main --validator "$validator"
clone "$l2" --depth 1 --branch lin
expect "10 shallow clone" 2 "$w" "$shell" "$check" --event push --candidate "$l2" --after "$l2" --before "$l1" \
    --forced false --created false --deleted false --ref refs/heads/lin --default-branch main --validator "$validator"
push "11 silent deletion of a claim" 1 "$del" "$base"
push "12 modification without a new revision" 1 "$silent" "$base"
push "13 valid new revision" 0 "$revised" "$base"
push "14 source changed without a revision" 1 "$source" "$base"
push "15 history entries removed" 1 "$nohistory" "$base"
push "16 harmless reorder" 0 "$reorder" "$base"
push "17 newline and format change (CRLF, line breaks)" 0 "$format" "$base"
clone "$l2"
expect "18 validator error" 2 "$w" "$shell" "$check" --event push --candidate "$l2" --after "$l2" --before "$l1" \
    --forced false --created false --deleted false --ref refs/heads/main --default-branch main --validator "$fake"
expect "18b validator missing" 2 "$w" "$shell" "$check" --event push --candidate "$l2" --after "$l2" --before "$l1" \
    --forced false --created false --deleted false --ref refs/heads/main --default-branch main --validator "$root/none"
pull "19 unreadable ref (a tree, not a commit)" 2 "$p1" "$tree"
pull "19b unreadable ref (abbreviated id)" 2 "$p1" "$(printf '%s' "$base" | cut -c1-12)"
clone "$del"
expect "20 bypass attempt through the environment" 1 "$w" env SKIP_CHECK=1 RESEARCH_HISTORY_SKIP=1 \
    AETERNUM_SKIP_RESEARCH_HISTORY=1 CI_SKIP=true GITHUB_EVENT_NAME=workflow_dispatch \
    "$shell" "$check" --event push --candidate "$del" --after "$del" --before "$base" \
    --forced false --created false --deleted false --ref refs/heads/main --default-branch main --validator "$validator"

# Further fail-closed cases.
pull "21 pull request not up to date with its target" 2 "$p1" "$l1"
clone "$l2"
expect "22 unrecognised event" 2 "$w" "$shell" "$check" --event schedule --candidate "$l2" --base "$base" --validator "$validator"
push "23 branch deletion" 2 "$l2" "$l1" --deleted true
clone "$base"
expect "24 default branch created from nothing" 2 "$w" "$shell" "$check" --event push --candidate "$base" --after "$base" \
    --before "$zero" --forced false --created true --deleted false --ref refs/heads/main --default-branch main --validator "$validator"
push "25 malformed flag" 2 "$l2" "$l1" --forced maybe
expect "26 usage error" 64 "$w" "$shell" "$check"
expect "27 unknown option (no skip flag exists)" 64 "$w" "$shell" "$check" --skip true --event push --candidate "$base" --validator "$validator"
clone "$l2"
git -C "$w" checkout -q --detach "$l1"
expect "28 checkout is not the candidate" 2 "$w" "$shell" "$check" --event push --candidate "$l2" --after "$l2" --before "$base" \
    --forced false --created false --deleted false --ref refs/heads/main --default-branch main --validator "$validator"

# Phase 5.3C: manual runs (workflow_dispatch) with the required input base_sha.
manual() { # name wanted-exit candidate base_sha [clone options...]
    name=$1 want=$2 cand=$3 bsha=$4
    shift 4
    if ! clone "$cand" "$@"; then
        failed=$((failed + 1))
        echo "FAIL  $name: clone"
        return
    fi
    expect "$name" "$want" "$w" "$shell" "$check" --event workflow_dispatch --candidate "$cand" --base "$bsha" --validator "$validator"
}
manual "34 manual run, valid base_sha" 0 "$l2" "$base"
clone "$l2"
expect "35 manual run without base_sha" 2 "$w" "$shell" "$check" --event workflow_dispatch --candidate "$l2" --validator "$validator"
manual "36 manual run, malformed base_sha (branch name)" 2 "$l2" main
manual "37 manual run, base_sha missing everywhere" 2 "$l2" 1111111111111111111111111111111111111111
manual "38 manual run, base_sha is a tree, not a commit" 2 "$l2" "$tree"
manual "39 manual run, base_sha not an ancestor" 2 "$l2" "$p1"
manual "40 manual run, base_sha is the candidate" 2 "$l2" "$l2"
manual "41 manual run, base_sha only on origin: fetched, then refused" 2 "$l2" "$p1" --single-branch --branch lin
manual "42 manual run, abbreviated base_sha" 2 "$l2" "$(printf '%s' "$base" | cut -c1-12)"
manual "43 manual run, comparison finds a silent deletion" 1 "$del" "$base"

# Choice of the trusted logic.
trusted="$root/trusted"
mkdir -p "$trusted/scripts"
cp "$check" "$trusted/scripts/check_research_history.sh"
old="$root/old"
mkdir -p "$old/scripts"
printf '#!/usr/bin/env sh\n# Phase 5.2 script without the protocol marker\n' >"$old/scripts/check_research_history.sh"
list="$root/bootstrap.txt"
printf '# comment\n%s approved for the test\n' "$base" >"$list"
expect "29 trusted ref with protocol 2: its logic is used" 0 "$root" sh -c "[ \"\$($shell '$selector' '$trusted' '$l1' '$list')\" = trusted ]"
expect "30 pre-protocol ref listed for bootstrap" 0 "$root" sh -c "[ \"\$($shell '$selector' '$old' '$base' '$list' 2>/dev/null)\" = bootstrap ]"
expect "31 pre-protocol ref not listed" 2 "$root" "$shell" "$selector" "$old" "$l1" "$list"
expect "32 bootstrap list missing" 2 "$root" "$shell" "$selector" "$old" "$base" "$root/none.txt"
expect "33 malformed trusted id" 2 "$root" "$shell" "$selector" "$trusted" "main" "$list"
pending="$root/pending.txt"
printf '%s proposed 2026-12-17; approval pending\n' "$base" >"$pending"
expect "44 bootstrap line pending, not approved" 2 "$root" "$shell" "$selector" "$old" "$base" "$pending"
longer="$root/longer.txt"
printf '%s0 approved for the test\n# %s approved in a comment\n' "$base" "$base" >"$longer"
expect "45 bootstrap needs the exact id (longer id, commented line)" 2 "$root" "$shell" "$selector" "$old" "$base" "$longer"
# The real list: exactly one approved line, for the authorised baseline.
real="$here/ci/research-history-bootstrap.txt"
approved=9b65cc3f5febd7c245a672cf9207b8844535c64c
expect "46 the repository list approves only $approved" 0 "$root" sh -c \
    "[ \"\$(grep -v '^#' '$real' | grep -c .)\" = 1 ] && grep -q '^$approved approved 20[0-9-]* by ' '$real'"
expect "47 the repository list selects bootstrap for $approved" 0 "$root" sh -c \
    "[ \"\$($shell '$selector' '$old' '$approved' '$real' 2>/dev/null)\" = bootstrap ]"

echo "research history: $passed passed, $failed failed"
[ "$failed" -eq 0 ]
