#!/usr/bin/perl
# Usage: perl -pi scripts/strip-dangling-mpc-md.pl FILE...
# Removes the pointers to sections of docs/MPC.md that exist only in the old file (marked "(as of ef9bcb8d0)" / "(as of d69de9ff6)"), with the parenthesis or
# separator that carried them: the comment around them states the fact itself. What it cannot place stays for a hand edit. Safe to run twice.
my $sec = qr/docs\/MPC\.md "[^"]*" \(as of (?:ef9bcb8d0|d69de9ff6)\)(?:, "[^"]*")*/;
s{ ?\((?:see )?$sec\)}{}g;                                  # " (docs/MPC.md "X" (as of ..))"
s{[,;:]? (?:see )?$sec(?=[).,;:]|$)}{}g;                    # ", docs/MPC.md "X" (as of ..)" at the end of a clause
