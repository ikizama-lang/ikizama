use strict; use warnings;
sub maps { my ($n) = @_; my %sq; my $i = 0; while ($i < $n) { $sq{$i} = $i * $i % 1000; $i = $i + 1; }
    my $t = 0; $i = 0; while ($i < $n) { $t = $t + $sq{$i * 7 % $n}; $i = $i + 1; } return $t; }
sub lists { my ($n) = @_; my @v; my $i = 0; while ($i < $n) { push @v, $i * 7919 % $n; $i = $i + 1; }
    my $t = 0; $i = 0; while ($i < $n) { $t = ($t + $v[$i] * $i) % 1000003; $i = $i + 1; }
    @v = sort { $a <=> $b } @v; return $t + $v[int($n / 2)]; }
print maps(500000), "\n"; print lists(1000000), "\n";
