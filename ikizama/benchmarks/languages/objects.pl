use strict; use warnings;
package Shape; sub area { die "abstract" }
package Rectangle; our @ISA = ('Shape'); sub new { my ($c, $w, $h) = @_; return bless { width => $w, height => $h }, $c; }
sub area { my $s = shift; return $s->{width} * $s->{height}; }
package Square; our @ISA = ('Shape'); sub new { my ($c, $side) = @_; return bless { side => $side }, $c; }
sub area { my $s = shift; return $s->{side} * $s->{side}; }
package Accumulator; sub new { return bless { total => 0 }, shift; }
sub add { my ($s, $v) = @_; $s->{total} = ($s->{total} + $v) % 1000003; } sub value { return $_[0]->{total}; }
package main;
sub areas { my ($n) = @_; my @shapes = (Rectangle->new(2, 3), Square->new(4), Rectangle->new(5, 1), Square->new(7));
    my $sum = Accumulator->new; my $i = 0; while ($i < $n) { $sum->add($shapes[$i % 4]->area); $i = $i + 1; } return $sum->value; }
print areas(2000000), "\n";
