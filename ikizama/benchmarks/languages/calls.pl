use strict; use warnings;
sub fibonacci { my ($n) = @_; return $n if $n < 2; return fibonacci($n - 1) + fibonacci($n - 2); }
sub clamp { my ($v, $lo, $hi) = @_; return $lo if $v < $lo; return $hi if $v > $hi; return $v; }
sub clamped { my ($n) = @_; my ($t, $i) = (0, 0); while ($i < $n) { $t = $t + clamp($i % 100, 10, 90); $i = $i + 1; } return $t; }
print fibonacci(30), "\n"; print clamped(2000000), "\n";
