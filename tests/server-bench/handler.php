<?php
declare(strict_types=1);

$small = str_repeat('K', 64);
$large = str_repeat('L', 16384);
return static function (array $request) use ($small, $large): array {
    if ($request['uri'] === '/wait') {
        usleep(10000);
    }
    if ($request['uri'] === '/browser') {
        return ['headers' => ['content-type' => 'text/html'],
            'body' => '<title>King interoperability</title><p>King browser via ' . htmlspecialchars($request['protocol']) . '</p>'];
    }
    return ['headers' => ['content-type' => 'application/octet-stream'],
        'body' => $request['uri'] === '/large' ? $large : $small];
};
