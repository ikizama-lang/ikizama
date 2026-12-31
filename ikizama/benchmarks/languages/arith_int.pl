use strict; use warnings; use integer;
sub mix { my ($n) = @_; my ($hash, $x, $i) = (0, 12345, 0);
    while ($i < $n) { $x = ($x * 1103515245 + 12345) % 2147483648; $hash = ($hash ^ ($x >> 3)) & 16777215; $hash = $hash + $i % 7; $i = $i + 1; }
    return $hash; }
print mix(5000000), "\n";
