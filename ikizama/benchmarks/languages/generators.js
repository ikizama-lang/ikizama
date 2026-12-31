function* naturals(n) { let i = 0; while (i < n) { yield i; i = i + 1; } }
function* filtered(predicate, values) { for (const x of values) if (predicate(x)) yield x; }
function summing(n) { let total = 0; for (const x of naturals(n)) total = total + x % 3; return total; }
function filtering(n) { let total = 0; for (const x of filtered(x => x % 5 == 0, naturals(n))) total = total + x % 7; return total; }
console.log(summing(2000000));
console.log(filtering(1000000));
