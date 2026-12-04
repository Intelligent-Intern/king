--TEST--
A Linux ticket-ring owner can exit under lock without blocking recovery or destroying other processes' tickets
--SKIPIF--
<?php
if (PHP_OS_FAMILY !== 'Linux') die('skip Linux robust mutex and OFD leases required');
if (!trim((string)shell_exec('command -v cc')) || !trim((string)shell_exec('command -v php-config'))) die('skip PHP headers and C compiler required');
?>
--FILE--
<?php
$bin = tempnam(sys_get_temp_dir(), 'king-owner-');
try {
    $cmd = 'cc -std=c11 -pthread -UNDEBUG $(php-config --includes) -I' .
        escapeshellarg(dirname(__DIR__) . '/include') . ' ' .
        escapeshellarg(__DIR__ . '/ticket_ring_owner_death.c') . ' -o ' . escapeshellarg($bin);
    passthru($cmd, $result);
    if ($result) throw new RuntimeException('fixture compilation failed');
    passthru(escapeshellarg($bin), $result);
    if ($result) throw new RuntimeException("owner-death test exited with $result");
    echo "OK\n";
} finally {
    if (is_file($bin)) unlink($bin);
}
?>
--EXPECT--
OK
