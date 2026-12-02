// break and continue
let i = 0;
while true {
    i = i + 1;
    if i % 2 == 0 { continue; }
    if i > 7 { break; }
    print i;
}

for x in range(0, 10) {
    if x == 3 { continue; }
    if x == 6 { break; }
    print x;
}

fn firstNegative(xs) {
    for x in xs {
        if x < 0 { return x; }
    }
    return nil;
}
print firstNegative([3, 5, -2, 9]);
print firstNegative([1]);

// closures created before a break keep their own variable
let saved = [];
for n in range(0, 5) {
    push(saved, fn() { return n; });
    if n == 2 { break; }
}
for f in saved { print f(); }
