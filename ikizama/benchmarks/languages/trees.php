<?php
class Tree { public function __construct(public $left, public $right) {} }
function make($depth) {
    if ($depth == 0) return new Tree(null, null);
    return new Tree(make($depth - 1), make($depth - 1));
}
function check($tree) {
    if ($tree === null) return 0;
    return 1 + check($tree->left) + check($tree->right);
}
function run($max_depth) {
    $long_lived = make($max_depth);
    $total = 0; $depth = 4;
    while ($depth <= $max_depth) {
        $iterations = 1 << ($max_depth - $depth + 4);
        $i = 0;
        while ($i < $iterations) { $total = $total + check(make($depth)); $i = $i + 1; }
        $depth = $depth + 2;
    }
    return $total + check($long_lived);
}
echo run(13), "\n";
