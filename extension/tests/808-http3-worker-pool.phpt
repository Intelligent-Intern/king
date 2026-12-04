--TEST--
HTTP/3 workers isolate blocking PHP handlers while QUIC and other streams progress
--SKIPIF--
<?php
if (!getenv('KING_LSQUIC_LIBRARY') || !extension_loaded('king')) die('skip LSQUIC build required');
if (!function_exists('pcntl_waitpid')) die('skip PCNTL required to verify worker reaping');
if (!trim((string)shell_exec('command -v openssl'))) die('skip openssl required');
exec(escapeshellarg(getenv('KING_TEST_AIOQUIC_PYTHON') ?: 'python3') . ' -c "import aioquic" 2>/dev/null', $output, $status);
if ($status !== 0) die('skip aioquic test peer required');
?>
--INI--
king.security_allow_config_override=1
--FILE--
<?php
$poolIni = "king.cluster_workers=2\nking.cluster_restart_crashed_workers=0";
$peerScript = 'http3_pool_peer.py';
$expectedWorkers = 2;
require __DIR__ . '/http3_pool_test.inc';
echo "OK\n";
?>
--EXPECT--
OK
