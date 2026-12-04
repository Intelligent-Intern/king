<?php
$dir = getenv('KING_TEST_POOL_DIR');
file_put_contents($dir . '/pids', getmypid() . "\n", FILE_APPEND | LOCK_EX);
while (is_file($dir . '/delay-bootstrap') && !is_file($dir . '/allow-bootstrap')) usleep(1000);
return static function (array $request) use ($dir): array {
    $path = $request['path'];
    if (str_starts_with($path, '/fair') || $path === '/exit' || str_starts_with($path, '/never')) {
        file_put_contents($dir . '/handled', $path . "\n", FILE_APPEND | LOCK_EX);
    }
    if ($path === '/deadline') {
        file_put_contents($dir . '/deadline.entered', (string)getmypid());
        sleep(60);
    }
    if (in_array($path, ['/sleep', '/cpu', '/cancel', '/occupied', '/stop'], true)) {
        file_put_contents($dir . $path . '.entered', (string)getmypid());
        $until = hrtime(true) + 10_000_000_000;
        while (!file_exists($dir . $path . '.release') && hrtime(true) < $until) {
            if ($path === '/cpu') {
                hash('sha256', str_repeat('x', 8192));
            } else {
                usleep(1000);
            }
        }
    }
    if ($path === '/throw') throw new RuntimeException('worker-local diagnostic');
    if ($path === '/exit') exit(12);
    return ['status' => 201, 'headers' => [
        'x-marker' => $request['headers']['x-marker'], 'x-pid' => (string)getmypid(),
    ], 'body' => $request['body']];
};
