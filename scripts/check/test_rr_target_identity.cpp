// Fixture for the DLSS RR sets' target identity (scripts/check/checks/rr_target_identity.py): the production
// LLCleanDlssRRVK::Targets (cut from llcleandlssrrvk.h) and its operator== (cut from llcleandlssrrvk.cpp), compiled
// over stand-in Vulkan handle types. ready() keeps a guide set only while the Want's targets compare equal, so a field
// operator== skips is a set left naming an old value (a freed MOT whose view handle came back: DEVICE_LOST).
//   SELF    a Targets compares equal to a copy of itself.
//   SWEEP   every 8-byte word of the struct (every handle, gbuf slot, serial, generation) changed alone makes the
//           two compare unequal -- in particular giMot / pdnMot with the same handle and a new serial.
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

typedef struct VkImageView_T* VkImageView;
typedef struct VkBuffer_T* VkBuffer;
typedef struct VkSampler_T* VkSampler;
#define VK_NULL_HANDLE nullptr

struct LLCleanDlssRRVK
{
#include TARGETS_FILE
};
#include EQ_FILE

int main()
{
    typedef LLCleanDlssRRVK::Targets T;
    int fails = 0;
    if (sizeof(T) % 8 != 0)
    {
        std::printf("Targets is %zu bytes, not whole 8-byte words: a narrower field was added (extend the sweep)\n",
                    sizeof(T));
        return 1;
    }
    T a;
    std::memset(&a, 0, sizeof(T));
    T b = a;
    if (!(a == b)) { std::printf("SELF: a Targets does not compare equal to its copy\n"); ++fails; }
    for (size_t off = 0; off < sizeof(T); off += 8)
    {
        T c = a;
        const uint64_t one = 1;
        std::memcpy(reinterpret_cast<char*>(&c) + off, &one, 8);
        if (a == c)
        {
            std::printf("SWEEP: the word at byte %zu changed alone and the targets still compare equal (a field "
                        "operator== does not compare: ready() keeps a set naming its old value)\n", off);
            ++fails;
        }
    }
    {
        T c = a;
        c.giMot = reinterpret_cast<VkImageView>(0x1000);
        T d = c;
        d.giMotSerial = c.giMotSerial + 1;
        if (c == d) { std::printf("SERIAL: giMot with the same handle and a new serial compares equal\n"); ++fails; }
        c.pdnMot = d.pdnMot = reinterpret_cast<VkImageView>(0x2000);
        d.giMotSerial = c.giMotSerial;
        d.pdnMotSerial = c.pdnMotSerial + 1;
        if (c == d) { std::printf("SERIAL: pdnMot with the same handle and a new serial compares equal\n"); ++fails; }
    }
    std::printf("%zu words swept\n", sizeof(T) / 8);
    return fails ? 1 : 0;
}
