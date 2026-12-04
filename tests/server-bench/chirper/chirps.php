<?php
function chirps(PDO $db, string $uri, int $port): array
{
    $path = parse_url($uri, PHP_URL_PATH);
    $fields = 'SELECT c.id,c.text,c.author_id,c.created_at,c.updated_at,a.username,a.created_at AS a_created,a.updated_at AS a_updated FROM chirps c JOIN authors a ON a.id=c.author_id';
    $timestamp = static fn(string $s): string => str_replace([' ','.000000'], ['T',''], $s).'Z';
    $row = static function (array $r) use ($timestamp): array {
        return ['id'=>$r['id'], 'text'=>$r['text'], 'author_id'=>$r['author_id'],
                'created_at'=>$timestamp($r['created_at']), 'updated_at'=>$timestamp($r['updated_at']),
                'author'=>['id'=>$r['author_id'], 'username'=>$r['username'],
                           'created_at'=>$timestamp($r['a_created']), 'updated_at'=>$timestamp($r['a_updated'])]];
    };
    if (preg_match('~^/api/v1/chirps/(\d+)$~D', $path, $match)) {
        $stmt = $db->prepare($fields.' WHERE c.id=?');
        $stmt->execute([(int)$match[1]]);
        $data = $stmt->fetch();
        if (!$data) return ['status'=>404,'body'=>''];
        $payload = $row($data);
    } elseif ($path === '/api/v1/chirps') {
        parse_str(parse_url($uri, PHP_URL_QUERY) ?? '', $params);
        $page = max(1, (int)($params['page'] ?? 1));
        $offset = ($page-1)*50;
        $total = (int)$db->query('SELECT COUNT(*) FROM chirps')->fetchColumn();
        $rows = array_map($row,$db->query($fields." ORDER BY c.id DESC LIMIT 50 OFFSET $offset")->fetchAll());
        $last = max(1,(int)ceil($total/50));
        $base = "http://127.0.0.1:$port/api/v1/chirps";
        $url = static fn(?int $p) => $p === null ? null : $base.'?page='.$p;
        $link = static fn(?int $p, string $label, bool $active=false) => ['url'=>$url($p),'label'=>$label,'page'=>$p,'active'=>$active];
        $prev = $page > 1 ? $page-1 : null;
        $next = $page < $last ? $page+1 : null;
        $links = [$link($prev,'&laquo; Previous')];
        for ($i=1; $i<=$last; $i++) $links[] = $link($i,(string)$i,$page===$i);
        $links[] = $link($next,'Next &raquo;');
        $payload = ['current_page'=>$page,'data'=>$rows,'first_page_url'=>$url(1),'from'=>$offset+1,
                    'last_page'=>$last,'last_page_url'=>$url($last),'links'=>$links,'next_page_url'=>$url($next),
                    'path'=>$base,'per_page'=>50,'prev_page_url'=>$url($prev),'to'=>$offset+count($rows),'total'=>$total];
    } else {
        return ['status'=>404,'body'=>''];
    }
    return ['status'=>200,'headers'=>['Content-Type'=>'application/json'],
            'body'=>json_encode($payload, JSON_THROW_ON_ERROR | JSON_UNESCAPED_SLASHES)];
}
