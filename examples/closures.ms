// Closures capture variables, not values.
fn makeCounter() {
    let count = 0;
    return fn() {
        count = count + 1;
        return count;
    };
}

let a = makeCounter();
let b = makeCounter();
print a();
print a();
print b();
print a();

fn adder(n) {
    return fn(x) { return x + n; };
}
let add5 = adder(5);
print add5(10);

// Every loop iteration has its own variable.
let fns = [];
for i in range(0, 3) {
    push(fns, fn() { return i * i; });
}
for f in fns {
    print f();
}

// Lexical scoping.
let x = "global";
{
    let x = "block";
    print x;
}
print x;
