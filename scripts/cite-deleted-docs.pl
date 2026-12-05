#!/usr/bin/perl
# Usage: perl -pi scripts/cite-deleted-docs.pl FILE...
# Gives every bare mention of a deleted release doc (CPU-REVIEW-*.md, VOICE-COUNT-GAIN-SPEC.md) the commit it can be read from, once:
#   X.md  ->  X.md (deleted, git show <commit>^:docs/release/X.md)
# Mentions that already carry the pointer are left alone, so running it twice changes nothing.
s{(?<!\^:docs/release/)(?<!\^:)(?:docs/release/)?(CPU-REVIEW-[A-Z-]+)\.md(?! \(deleted)}{$1.md (deleted, git show 1f606ba0b^:docs/release/$1.md)}g;
s{(?<!\^:docs/release/)(?<!\^:)(?:docs/release/)?VOICE-COUNT-GAIN-SPEC\.md(?! \(deleted)}{VOICE-COUNT-GAIN-SPEC.md (deleted, git show 92a7901cf^:docs/release/VOICE-COUNT-GAIN-SPEC.md)}g;
