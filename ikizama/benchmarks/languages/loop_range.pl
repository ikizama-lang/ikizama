use strict; use warnings;
sub sum_to { my ($n) = @_; my $t = 0; for my $i (0 .. $n - 1) { $t = $t + $i; } return $t; }
print sum_to(20000000), "\n";
