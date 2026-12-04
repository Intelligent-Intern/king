local threads = {}
function setup(t)
    threads[#threads + 1] = t
end
function init()
    ok, bad, seq, detail = 0, 0, 0, 0
    if wrk.path == "/api/v1/chirps" then
        valid = dofile("valid-" .. wrk.port .. ".lua")
        paths = {wrk.path, wrk.path.."?page=2", wrk.path.."?page=1"}
        frames = {}
        for _,path in ipairs(paths) do frames[path] = wrk.format("GET",path) end
        for id=101,200 do
            local path = wrk.path.."/"..id
            frames[path] = wrk.format("GET",path)
        end
    else
        frame = wrk.format()
    end
end
function request()
    if not valid then return frame end
    local ix = seq % 10
    seq = seq + 1
    if ix < 5 then return frames[paths[1]] end
    if ix < 7 then return frames[paths[2]] end
    if ix < 8 then return frames[paths[3]] end
    local pool = detail % 5 == 4 and 100 or 20
    local id = 200 - (math.floor(detail / 5) % pool)
    detail = detail + 1
    return frames[wrk.path.."/"..id]
end
function response(status, headers, body)
    if status == 200 and ((valid and valid[body]) or (wrk.path == "/up" and #body == 0) or
        (wrk.path == "/json" and body == '{"message":"Hallo King","id":42}')) then
        ok = ok + 1
    else
        bad = bad + 1
    end
end
function done(s, lat, requests)
    local good, wrong = 0, 0
    for _, t in ipairs(threads) do
        good = good + t:get("ok")
        wrong = wrong + t:get("bad")
    end
    io.write(string.format("METRIC %d %d %d %d %d %d %d %d %d %d %d\n",
        s.duration, s.requests, good, wrong, lat:percentile(50), lat:percentile(95), lat:percentile(99),
        s.errors.connect, s.errors.read, s.errors.write, s.errors.timeout))
end
