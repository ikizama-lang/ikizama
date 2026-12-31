use strict; use warnings;
sub count_to { my ($n) = @_; my $i = 0; while ($i < $n) { $i = $i + 1; } return $i; }
print count_to(20000000), "\n";
