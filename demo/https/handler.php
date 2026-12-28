<?php
declare(strict_types=1);

return static function (array $request): array {
    return [
        'headers' => ['Content-Type' => 'application/json'],
        'body' => json_encode([
            'message' => 'Hello from King',
            'protocol' => $request['protocol'],
            'path' => $request['uri'],
        ], JSON_THROW_ON_ERROR | JSON_UNESCAPED_SLASHES),
    ];
};
