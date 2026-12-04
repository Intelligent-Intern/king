--TEST--
HTTP/3 bounded admission, fair dispatch, queue expiry, execution timeout and budgeted worker recovery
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
$poolIni = "king.cluster_workers=1\nking.cluster_max_restarts_per_worker=1\nking.cluster_restart_interval_sec=3";
$peerScript = 'http3_recovery_peer.py';
$expectedWorkers = 5;
require __DIR__ . '/http3_pool_test.inc';
echo "OK\n";
?>
--EXPECT--
OK
