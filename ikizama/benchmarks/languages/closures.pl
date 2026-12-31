use strict; use warnings;
sub make_counter { my ($step) = @_; my $count = 0; return sub { $count = $count + $step; return $count; }; }
sub apply { my ($f, $v) = @_; return $f->($v); }
sub counting { my ($n) = @_; my $next = make_counter(3); my ($last, $i) = (0, 0); while ($i < $n) { $last = $next->(); $i = $i + 1; } return $last; }
sub applying { my ($n) = @_; my $offset = 7; my $add = sub { return $_[0] + $offset; }; my ($t, $i) = (0, 0);
    while ($i < $n) { $t = apply($add, $t) % 1000003; $i = $i + 1; } return $t; }
print counting(3000000), "\n"; print applying(2000000), "\n";
