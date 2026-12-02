// Recursive Fibonacci.
fn fib(n) {
    if n < 2 { return n; }
    return fib(n - 1) + fib(n - 2);
}

for i in range(0, 15) {
    print fib(i);
}
print "fib(20) = " + str(fib(20));
