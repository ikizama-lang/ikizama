use strict; use warnings; no warnings 'recursion';
sub make { my ($d) = @_; return [undef, undef] if $d == 0; return [make($d - 1), make($d - 1)]; }
sub check { my ($t) = @_; return 0 unless defined $t; return 1 + check($t->[0]) + check($t->[1]); }
sub run { my ($max) = @_; my $long = make($max); my ($total, $depth) = (0, 4);
    while ($depth <= $max) { my $it = 1 << ($max - $depth + 4); my $i = 0;
        while ($i < $it) { $total = $total + check(make($depth)); $i = $i + 1; } $depth = $depth + 2; }
    return $total + check($long); }
print run(13), "\n";
