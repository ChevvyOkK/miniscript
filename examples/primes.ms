// Trial division with while, %, and early return.
fn isPrime(n) {
    if n < 2 { return false; }
    let d = 2;
    while d * d <= n {
        if n % d == 0 { return false; }
        d = d + 1;
    }
    return true;
}

let found = [];
for n in range(0, 30) {
    if isPrime(n) { push(found, n); }
}
print found;
