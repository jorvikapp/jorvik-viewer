// Rules of jvhoplink.h (run by checks/hop_link.py).
#include "jvhoplink.h"

#include <cstdio>

static int failures = 0;
static void expect(bool ok, const char* what)
{
    if (!ok)
    {
        ++failures;
        std::printf("FAIL: %s\n", what);
    }
}

int main()
{
    using JVHopLink::parse;
    JVHopLink::Link l;
    expect(parse("hop://hg.example.org:8002/My%20Region/128/96/24", l) && l.lookupName() == "hg.example.org:8002:My Region" && l.hasPos
               && l.x == 128.f && l.y == 96.f && l.z == 24.f, "region and position");
    expect(l.url() == "hop://hg.example.org:8002/My%20Region/128/96/24", "written back the same");
    JVHopLink::Link again;
    expect(parse(l.url(), again) && again.lookupName() == l.lookupName() && again.z == l.z, "reads its own link");
    expect(parse("HOP://example.org/Plaza", l) && l.lookupName() == "example.org:80:Plaza" && !l.hasPos && l.x == 128.f, "any case, default port");
    expect(parse("hop://example.org:8002/", l) && l.lookupName() == "example.org:8002" && l.url() == "hop://example.org:8002/", "default region");
    expect(parse("hop://example.org:8002", l) && l.lookupName() == "example.org:8002", "no slash");
    expect(parse("hop://example.org:8002/My Region/1.5/2", l) && l.x == 1.f && l.y == 2.f && l.z == 0.f, "plain space, decimals, no z");
    expect(parse("hop://example.org:8002/A/33/1250/24", l) && l.x == 33.f && l.y == 1250.f && l.url() == "hop://example.org:8002/A/33/1250/24", "a large region");
    expect(parse("hop://example.org:8002/A/9000/99999999999/9000", l) && l.x == 8191.f && l.y == 8191.f && l.z == 4096.f, "kept inside the largest region");
    expect(parse("hop://example.org:8002/A/?x=1#y", l) && l.region == "A" && !l.hasPos, "query and trailing slash dropped");
    expect(parse("hop://example.org:8002/100%/1/2/3", l) && l.region == "100%", "lone percent");
    expect(parse(l.url(), again) && again.region == "100%", "lone percent written back");
    expect(parse("hop://example.org:8002/a%2Fb/1/2/3", l) && l.region == "a/b" && parse(l.url(), again) && again.region == "a/b", "escaped slash");
    for (const char* bad : { "", "hop:/", "hop://", "hop:///Region", "http://example.org/A", "hop://example.org:/A", "hop://example.org:0/A",
                             "hop://example.org:99999/A", "hop://example.org:80a/A", "hop://user@example.org/A", "hop://$(id)/A", "hop://a b/A",
                             "hop://example.org/A%0AB", "hop://example.org/A%3C%2Fnolink%3E", "hop://example.org/A/x/y/z", "hop://example.org/A/-1/2/3",
                             "hop://example.org/A/1.2.3/2/3" })
        expect(!parse(bad, l), bad);
    expect(!parse("hop://example.org/" + std::string(200, 'a'), l), "long name");
    expect(!parse("hop://example.org/" + std::string(5000, 'a'), l), "long link");
    return failures ? 1 : 0;
}
