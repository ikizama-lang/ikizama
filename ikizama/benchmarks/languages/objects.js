class Shape { area() { throw new Error("abstract"); } }
class Rectangle extends Shape { constructor(w, h) { super(); this.width = w; this.height = h; } area() { return this.width * this.height; } }
class Square extends Shape { constructor(s) { super(); this.side = s; } area() { return this.side * this.side; } }
class Accumulator { constructor() { this.total = 0; } add(v) { this.total = (this.total + v) % 1000003; } value() { return this.total; } }
function areas(n) {
    const shapes = [new Rectangle(2, 3), new Square(4), new Rectangle(5, 1), new Square(7)];
    const sum = new Accumulator(); let i = 0;
    while (i < n) { sum.add(shapes[i % 4].area()); i = i + 1; }
    return sum.value();
}
console.log(areas(2000000));
