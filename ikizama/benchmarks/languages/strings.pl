use strict; use warnings; use utf8;
sub concatenating { my ($n) = @_; my ($t, $i) = (0, 0);
    while ($i < $n) { my $text = "テスト文字列 " . $i; $t = $t + length($text); $i = $i + 1; } return $t; }
sub interpolating { my ($n) = @_; my ($t, $i) = (0, 0);
    while ($i < $n) { my $text = "item $i of $n: " . ($i * 2); $t = $t + 1 if index($text, "99") >= 0; $i = $i + 1; } return $t; }
print concatenating(2000000), "\n"; print interpolating(1000000), "\n";
