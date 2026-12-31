use strict; use warnings;
sub leibniz { my ($n) = @_; my ($sum, $sign, $d, $i) = (0.0, 1.0, 1.0, 0);
    while ($i < $n) { $sum = $sum + $sign / $d; $sign = -$sign; $d = $d + 2.0; $i = $i + 1; } return 4.0 * $sum; }
sub oscillator { my ($n) = @_; my ($p, $v, $dt, $i) = (1.0, 0.0, 0.001, 0);
    while ($i < $n) { my $f = -$p * 4.0 - $v * 0.1; $v = $v + $f * $dt; $p = $p + $v * $dt; $i = $i + 1; } return $p; }
printf("%.9f\n", leibniz(4000000)); printf("%.9f\n", oscillator(2000000));
