#!/usr/bin/perl
# Usage: perl -pi scripts/strip-archived-doc.pl FILE...
# Removes the citations of a doc that no longer exists ("archived-doc", "archived-doc task E7", "archived-doc 4.25", "archived-doc sections 3 and 4") from a
# comment or table cell, together with the parentheses or the comma that carried them. What it cannot place grammatically stays for a hand edit
# (the caller greps for the marker afterwards). Safe to run twice.
my $ref = qr/archived-doc(?: (?:task |sections? |WP-?|Q)?[A-Z]?[0-9][0-9.A-Za-z]*(?:(?: and |, | \/ )[0-9][0-9.]*)*)?/;
s{ \((?:see |data: )?$ref\)}{}g;                      # " (archived-doc task E7)"
s{\((?:see )?$ref, }{(}g;                             # "(archived-doc, rest)"
s{, $ref\)}{)}g;                                      # "(rest, archived-doc 4.25)"
s{[,;] $ref(?=[.,;)\s]|$)}{}g;                        # "text, archived-doc 4.25."
s{ (?:and|in|of|from) $ref(?=[.,;)\s]|$)}{}g;         # "TODO.md and archived-doc."
s{ \((?:[A-Za-z]+ \d+) of archived-doc\)}{}g;         # " (WP1 of archived-doc)"
s{ of archived-doc(?: [0-9][0-9.]*)?(?=[.,;)\s]|$)}{}g;
s{// $ref\.$}{//}g;
s{ ?\(archived-doc[^()]*(?:\([^()]*\))?[^()]*\)}{}g;                      # any other parenthesis that is only a citation
s{^(\s*(?://|#)) archived-doc [A-Z]?[0-9][0-9.]*(?: & [0-9.]+)?: }{$1 }; # "// archived-doc 4.11 & 4.21: text"
s{^(\s*(?://|#|///)) archived-doc (?:A|S)[0-9]+: }{$1 };
s{; archived-doc [Q0-9.A-Z ]*$}{};
