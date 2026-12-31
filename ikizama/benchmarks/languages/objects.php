<?php
abstract class Shape { abstract public function area(); }
class Rectangle extends Shape {
    public function __construct(private $width, private $height) {}
    public function area() { return $this->width * $this->height; }
}
class Square extends Shape {
    public function __construct(private $side) {}
    public function area() { return $this->side * $this->side; }
}
class Accumulator {
    private $total = 0;
    public function add($value) { $this->total = ($this->total + $value) % 1000003; }
    public function value() { return $this->total; }
}
function areas($n) {
    $shapes = [new Rectangle(2, 3), new Square(4), new Rectangle(5, 1), new Square(7)];
    $sum = new Accumulator(); $i = 0;
    while ($i < $n) { $sum->add($shapes[$i % 4]->area()); $i = $i + 1; }
    return $sum->value();
}
echo areas(2000000), "\n";
