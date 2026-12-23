/* Build shim for decanter's tests/d3d12/d12t.c when linking with zig/lld instead of mingw-gcc.
 * decanter links with -nostdlib -e start; zig's driver always pulls the mingw CRT, so we let the CRT
 * start up normally and forward main() to the test's own entry point. start() never returns. */
void start(void);
int main(void) { start(); return 0; }
