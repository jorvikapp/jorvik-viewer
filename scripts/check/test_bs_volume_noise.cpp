// Fixture for the split volume's per-cell sequence (scripts/check/checks/bs_volume_noise.py): the volume FS's own
// bsCellHash + bsSeq (glslc -E of kWorldBsVolumeSpv, cut and turned into C++) evaluated over a 160 x 90 grid of cells
// at frame 0 -- each cell's sequence offset, one per line, row by row (x fastest). The check measures the offsets'
// drift down each column.
#include <cstdio>
#include FN_FILE

int main(int argc, char** argv)
{
    const int W = 160, H = 90, Z = 7;
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x)
            std::printf("%.9g\n", (double)bsSeq(ivec3(x, y, Z), 0u));
    return 0;
}
