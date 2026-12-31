class Tree { constructor(left, right) { this.left = left; this.right = right; } }
function make(depth) { if (depth == 0) return new Tree(null, null); return new Tree(make(depth - 1), make(depth - 1)); }
function check(tree) { if (tree === null) return 0; return 1 + check(tree.left) + check(tree.right); }
function run(maxDepth) {
    const longLived = make(maxDepth); let total = 0, depth = 4;
    while (depth <= maxDepth) {
        const iterations = 1 << (maxDepth - depth + 4); let i = 0;
        while (i < iterations) { total = total + check(make(depth)); i = i + 1; }
        depth = depth + 2;
    }
    return total + check(longLived);
}
console.log(run(13));
