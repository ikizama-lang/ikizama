function makeCounter(step) { let count = 0; return () => { count = count + step; return count; }; }
function apply(f, value) { return f(value); }
function counting(n) {
    const next = makeCounter(3); let last = 0, i = 0;
    while (i < n) { last = next(); i = i + 1; }
    return last;
}
function applying(n) {
    const offset = 7; const add = x => x + offset; let total = 0, i = 0;
    while (i < n) { total = apply(add, total) % 1000003; i = i + 1; }
    return total;
}
console.log(counting(3000000));
console.log(applying(2000000));
