// The sample fingerprint (src/formats/NOTES.md, Fingerprint): XXH64 against xxHash's published test
// vectors, and the head-and-tail rule over files of every size class.

#include "formats/Fingerprint.h"

#include <catch2/catch_test_macros.hpp>

#include <random>
#include <vector>

using namespace agate;
using namespace agate::formats;

namespace
{
    /** xxHash's sanity buffer (cli/xsum_sanity_check.c): byte i is the top byte of 2654435761 · 11400714785074694797^i mod 2^64. */
    std::vector<unsigned char> sanityBuffer (size_t size)
    {
        std::vector<unsigned char> buffer (size);
        std::uint64_t byteGen = 2654435761u;
        for (auto& b : buffer)
        {
            b = (unsigned char) (byteGen >> 56);
            byteGen *= 11400714785074694797ull;
        }
        return buffer;
    }

    struct Vector
    {
        std::uint32_t length;
        std::uint64_t seed, hash;
    };

    // A sample of the 8,322 XXH64 entries of xxHash's tests/sanity_test_vectors.h (dev branch, fetched
    // 2026-12-03; xxHash is BSD-2-Clause, Copyright Yann Collet): every length 0–70 with both seeds,
    // which covers each stripe and tail boundary, and a spread up to the table's 4,160 bytes.
    // All 8,322 entries were checked once against this implementation (NOTES.md, Fingerprint).
    const Vector vectors[] {
    { 0, 0x0000000000000000ull, 0xef46db3751d8e999ull }, { 0, 0x000000009e3779b1ull, 0xac75fda2929b17efull },
    { 1, 0x0000000000000000ull, 0xe934a84adb052768ull }, { 1, 0x000000009e3779b1ull, 0x5014607643a9b4c3ull },
    { 2, 0x0000000000000000ull, 0x5d48cd60a77e23ffull }, { 2, 0x000000009e3779b1ull, 0x9e93152232d54a39ull },
    { 3, 0x0000000000000000ull, 0xff7e1959cb50794aull }, { 3, 0x000000009e3779b1ull, 0xaa8584e83660f7d1ull },
    { 4, 0x0000000000000000ull, 0x9136a0dca57457eeull }, { 4, 0x000000009e3779b1ull, 0xcaab286bd8e9fdb5ull },
    { 5, 0x0000000000000000ull, 0x9b046fb1397f09a5ull }, { 5, 0x000000009e3779b1ull, 0x2af5249930f984ecull },
    { 6, 0x0000000000000000ull, 0xc72565b7154268a8ull }, { 6, 0x000000009e3779b1ull, 0xca4c6723580e8ef6ull },
    { 7, 0x0000000000000000ull, 0x6c83909a9f01ed25ull }, { 7, 0x000000009e3779b1ull, 0xf98d03b1ad6f9293ull },
    { 8, 0x0000000000000000ull, 0xcdbcf538e71d1348ull }, { 8, 0x000000009e3779b1ull, 0xfe0c047a5353cdacull },
    { 9, 0x0000000000000000ull, 0x554b1ae991eda6b6ull }, { 9, 0x000000009e3779b1ull, 0x7908265248f6d73full },
    { 10, 0x0000000000000000ull, 0x5d00e7351392ea84ull }, { 10, 0x000000009e3779b1ull, 0x2a8ae16b86cd2f12ull },
    { 11, 0x0000000000000000ull, 0x6345d5746f35da70ull }, { 11, 0x000000009e3779b1ull, 0xeaa08a8c8be3cccfull },
    { 12, 0x0000000000000000ull, 0x0723bf50086ead9aull }, { 12, 0x000000009e3779b1ull, 0x8252819f4e506951ull },
    { 13, 0x0000000000000000ull, 0xc2e5013e3c40bcf7ull }, { 13, 0x000000009e3779b1ull, 0x4df437a291cb1039ull },
    { 14, 0x0000000000000000ull, 0x8282dcc4994e35c8ull }, { 14, 0x000000009e3779b1ull, 0xc3bd6bf63deb6df0ull },
    { 15, 0x0000000000000000ull, 0x180719316d622d84ull }, { 15, 0x000000009e3779b1ull, 0xd61105c20e91f99full },
    { 16, 0x0000000000000000ull, 0x98c90b57fdfcb55cull }, { 16, 0x000000009e3779b1ull, 0xc900ad2d536b607eull },
    { 17, 0x0000000000000000ull, 0x0d39a2d051a30c2cull }, { 17, 0x000000009e3779b1ull, 0x495cd68a647c7a22ull },
    { 18, 0x0000000000000000ull, 0x33e84a4333b2b2ebull }, { 18, 0x000000009e3779b1ull, 0x2325a30cca1a66ddull },
    { 19, 0x0000000000000000ull, 0xe91c6ef31fc08f82ull }, { 19, 0x000000009e3779b1ull, 0x06809662799b7d6full },
    { 20, 0x0000000000000000ull, 0x5f8c68355769439eull }, { 20, 0x000000009e3779b1ull, 0x97218696c2d29602ull },
    { 21, 0x0000000000000000ull, 0x42b0b8ee353ac461ull }, { 21, 0x000000009e3779b1ull, 0x7fc0bb451b83a633ull },
    { 22, 0x0000000000000000ull, 0x65c935c6978098b1ull }, { 22, 0x000000009e3779b1ull, 0xc4a0dd14bf835c13ull },
    { 23, 0x0000000000000000ull, 0xd2460ecc840b74ddull }, { 23, 0x000000009e3779b1ull, 0x4b44e8de7a396773ull },
    { 24, 0x0000000000000000ull, 0xf75a6dea42dc5bf4ull }, { 24, 0x000000009e3779b1ull, 0x8b7c67eb59778e22ull },
    { 25, 0x0000000000000000ull, 0x52faa43c3f20b994ull }, { 25, 0x000000009e3779b1ull, 0xc4fec92eac2c3b8aull },
    { 26, 0x0000000000000000ull, 0x8db7831ec345f9a3ull }, { 26, 0x000000009e3779b1ull, 0x2c2a80bcad321466ull },
    { 27, 0x0000000000000000ull, 0x88945aa08051fc2dull }, { 27, 0x000000009e3779b1ull, 0x3401af8ef28fd410ull },
    { 28, 0x0000000000000000ull, 0x64cd9e8c96a9e2ddull }, { 28, 0x000000009e3779b1ull, 0x8160fb8c20b48287ull },
    { 29, 0x0000000000000000ull, 0x8c8f345b634ac2b9ull }, { 29, 0x000000009e3779b1ull, 0x5a327c78e4ad6678ull },
    { 30, 0x0000000000000000ull, 0xe2677241d4c46cafull }, { 30, 0x000000009e3779b1ull, 0xb1b2b51c93af4866ull },
    { 31, 0x0000000000000000ull, 0x299b39a290e6d783ull }, { 31, 0x000000009e3779b1ull, 0xda673d5feb5c1d79ull },
    { 32, 0x0000000000000000ull, 0x18b216492bb44b70ull }, { 32, 0x000000009e3779b1ull, 0xb3f33bdf93ade409ull },
    { 33, 0x0000000000000000ull, 0x55c8dc3e578f5b59ull }, { 33, 0x000000009e3779b1ull, 0xe92c292f64bc3071ull },
    { 34, 0x0000000000000000ull, 0xd0ce7cbae371beb2ull }, { 34, 0x000000009e3779b1ull, 0xc509c460280bbb12ull },
    { 35, 0x0000000000000000ull, 0xcb0aa8e2a7a29707ull }, { 35, 0x000000009e3779b1ull, 0xece3515c236504c7ull },
    { 36, 0x0000000000000000ull, 0x0ae67584084dc6a4ull }, { 36, 0x000000009e3779b1ull, 0x57c73f9e3a6fc2c6ull },
    { 37, 0x0000000000000000ull, 0x292f5332c92b73ceull }, { 37, 0x000000009e3779b1ull, 0x7762425b2e89dad3ull },
    { 38, 0x0000000000000000ull, 0x5f398e2a8478bed3ull }, { 38, 0x000000009e3779b1ull, 0xe842d306dc53e621ull },
    { 39, 0x0000000000000000ull, 0xb888caf07592b1b3ull }, { 39, 0x000000009e3779b1ull, 0x602e74d43465ac3dull },
    { 40, 0x0000000000000000ull, 0x23b3810d7d8b1731ull }, { 40, 0x000000009e3779b1ull, 0x5a57f246772bc540ull },
    { 41, 0x0000000000000000ull, 0x5342c966c7f3d5f4ull }, { 41, 0x000000009e3779b1ull, 0xb213ffb25feb1ccdull },
    { 42, 0x0000000000000000ull, 0x77454b74f1dbbf63ull }, { 42, 0x000000009e3779b1ull, 0xaed0ce7ea4202741ull },
    { 43, 0x0000000000000000ull, 0x9904c9350f597190ull }, { 43, 0x000000009e3779b1ull, 0xa071200735e57a6aull },
    { 44, 0x0000000000000000ull, 0x24ec2b3d0e442641ull }, { 44, 0x000000009e3779b1ull, 0x831b7452e64eb328ull },
    { 45, 0x0000000000000000ull, 0x4ec307ebe0a650a4ull }, { 45, 0x000000009e3779b1ull, 0x66bda694a1fd3023ull },
    { 46, 0x0000000000000000ull, 0x7dd1c5514b2240efull }, { 46, 0x000000009e3779b1ull, 0xd238e617805ea9bbull },
    { 47, 0x0000000000000000ull, 0x84a42e167cbd1fefull }, { 47, 0x000000009e3779b1ull, 0xa474b31a5132a541ull },
    { 48, 0x0000000000000000ull, 0xfd0feeac7a939933ull }, { 48, 0x000000009e3779b1ull, 0x6ffe2f43a24c2302ull },
    { 49, 0x0000000000000000ull, 0xa91bff78a7185b66ull }, { 49, 0x000000009e3779b1ull, 0xe858b13c918498ecull },
    { 50, 0x0000000000000000ull, 0xdffe9f293ddd101dull }, { 50, 0x000000009e3779b1ull, 0x46521a048859ce7aull },
    { 51, 0x0000000000000000ull, 0x2332585c18d7483aull }, { 51, 0x000000009e3779b1ull, 0x788846b44826a5d1ull },
    { 52, 0x0000000000000000ull, 0x5a0056511f9dd653ull }, { 52, 0x000000009e3779b1ull, 0x1c0081f84c6d32dbull },
    { 53, 0x0000000000000000ull, 0x4426a2f5c8d59469ull }, { 53, 0x000000009e3779b1ull, 0x4270188315f2cc31ull },
    { 54, 0x0000000000000000ull, 0x39eaf8893520636aull }, { 54, 0x000000009e3779b1ull, 0xb6d6e8b68c7ef7a2ull },
    { 55, 0x0000000000000000ull, 0xafea98cc4e92f7e1ull }, { 55, 0x000000009e3779b1ull, 0xe6d5c88b9135e579ull },
    { 56, 0x0000000000000000ull, 0xb7a6414b8d3e2597ull }, { 56, 0x000000009e3779b1ull, 0xb6bd2cbfb6a64017ull },
    { 57, 0x0000000000000000ull, 0xf33d64569cd4b1c0ull }, { 57, 0x000000009e3779b1ull, 0xb9b235447e24ca28ull },
    { 58, 0x0000000000000000ull, 0x93fa072f0e8fe7caull }, { 58, 0x000000009e3779b1ull, 0xb8d0d6211b80ea15ull },
    { 59, 0x0000000000000000ull, 0x4f2890576949d6edull }, { 59, 0x000000009e3779b1ull, 0x11e586b470b7224eull },
    { 60, 0x0000000000000000ull, 0x3378c44f459c290bull }, { 60, 0x000000009e3779b1ull, 0xa7c18f722446e5c8ull },
    { 61, 0x0000000000000000ull, 0x40d486fdddad5cb7ull }, { 61, 0x000000009e3779b1ull, 0x980bde3212e2f025ull },
    { 62, 0x0000000000000000ull, 0x21664c60c551cc87ull }, { 62, 0x000000009e3779b1ull, 0x128ac6f704b8a0f7ull },
    { 63, 0x0000000000000000ull, 0xa9efbe0fa0f3f4e7ull }, { 63, 0x000000009e3779b1ull, 0x6c911fadb05b6fc2ull },
    { 64, 0x0000000000000000ull, 0xef558f8acac2b5cdull }, { 64, 0x000000009e3779b1ull, 0xb5eeba99264cc44full },
    { 65, 0x0000000000000000ull, 0xde0f20dc2631af7aull }, { 65, 0x000000009e3779b1ull, 0xd3f6ff3941e310caull },
    { 66, 0x0000000000000000ull, 0xcf1e52ede1c505c4ull }, { 66, 0x000000009e3779b1ull, 0xbce7b3488a29efb1ull },
    { 67, 0x0000000000000000ull, 0x0965df7219d2e741ull }, { 67, 0x000000009e3779b1ull, 0x1862e884abdc704cull },
    { 68, 0x0000000000000000ull, 0x1b8378e923b247a7ull }, { 68, 0x000000009e3779b1ull, 0x25e6f985e36492efull },
    { 69, 0x0000000000000000ull, 0x43f2b606ad9ba362ull }, { 69, 0x000000009e3779b1ull, 0x81f00574a346f668ull },
    { 70, 0x0000000000000000ull, 0xd9c3413222f1dea4ull }, { 70, 0x000000009e3779b1ull, 0xe01652426aa1774cull },
    { 97, 0x0000000000000000ull, 0x097b16e4e9b0a2e3ull }, { 97, 0x000000009e3779b1ull, 0x9704e5147fdcc4f4ull },
    { 127, 0x0000000000000000ull, 0x3c7a21119aa662b0ull }, { 127, 0x000000009e3779b1ull, 0xb0d6dc189c06ceedull },
    { 128, 0x0000000000000000ull, 0x90ca021457d96dc5ull }, { 128, 0x000000009e3779b1ull, 0xed9340a202bcd1cfull },
    { 129, 0x0000000000000000ull, 0x41c280132d697abaull }, { 129, 0x000000009e3779b1ull, 0x1668b87489935ff5ull },
    { 194, 0x0000000000000000ull, 0x46a382cc7b5d8281ull }, { 194, 0x000000009e3779b1ull, 0xfd7645ca691dfb7dull },
    { 255, 0x0000000000000000ull, 0xa80f35bb0dc8e3a7ull }, { 255, 0x000000009e3779b1ull, 0x8e7a59762640754full },
    { 256, 0x0000000000000000ull, 0x5e3f5bf94d574981ull }, { 256, 0x000000009e3779b1ull, 0x34733cbd9cc1b0d5ull },
    { 257, 0x0000000000000000ull, 0xd36cf327dcf12221ull }, { 257, 0x000000009e3779b1ull, 0x0e59955420f8807bull },
    { 291, 0x0000000000000000ull, 0x21f05a66a9eb9a58ull }, { 291, 0x000000009e3779b1ull, 0xd00817cb66d5cb2dull },
    { 388, 0x0000000000000000ull, 0x0d44d47a8b8e172cull }, { 388, 0x000000009e3779b1ull, 0xf56543f493851bb7ull },
    { 485, 0x0000000000000000ull, 0xc023b1db24605e35ull }, { 485, 0x000000009e3779b1ull, 0xe68814f0ab2b750aull },
    { 582, 0x0000000000000000ull, 0x677d89aefb86101eull }, { 582, 0x000000009e3779b1ull, 0xff958987e17a9409ull },
    { 679, 0x0000000000000000ull, 0xb23edf020b943ea0ull }, { 679, 0x000000009e3779b1ull, 0x5425739195f5c00cull },
    { 776, 0x0000000000000000ull, 0x8b88372929bdea9aull }, { 776, 0x000000009e3779b1ull, 0xfc1c6e3b87a91e85ull },
    { 873, 0x0000000000000000ull, 0x6dda6ad4ba4323c2ull }, { 873, 0x000000009e3779b1ull, 0xfcec2e73753d4906ull },
    { 970, 0x0000000000000000ull, 0xae0ea7f413ca1ef5ull }, { 970, 0x000000009e3779b1ull, 0xc353e324d2a28d0dull },
    { 1023, 0x0000000000000000ull, 0xaac72718b7620924ull }, { 1023, 0x000000009e3779b1ull, 0xe0935af8c59b7e98ull },
    { 1024, 0x0000000000000000ull, 0x4775bf7cace4d177ull }, { 1024, 0x000000009e3779b1ull, 0x238cf9296898b465ull },
    { 1025, 0x0000000000000000ull, 0x847fa6006d7c2ac0ull }, { 1025, 0x000000009e3779b1ull, 0xb2a65f21fb8d0f5eull },
    { 1067, 0x0000000000000000ull, 0x763b7c6f61794267ull }, { 1067, 0x000000009e3779b1ull, 0x710d42a53e21f189ull },
    { 1164, 0x0000000000000000ull, 0x27f4365ceb48e09dull }, { 1164, 0x000000009e3779b1ull, 0x6ea0e954f8cc9f28ull },
    { 1261, 0x0000000000000000ull, 0x0e91c1d363780bbaull }, { 1261, 0x000000009e3779b1ull, 0x79dafa2a931aa790ull },
    { 1358, 0x0000000000000000ull, 0x859c256485f976e7ull }, { 1358, 0x000000009e3779b1ull, 0x6503ce93831ec22eull },
    { 1455, 0x0000000000000000ull, 0x8833e666865f2e5full }, { 1455, 0x000000009e3779b1ull, 0x8278069ed1f682cbull },
    { 1552, 0x0000000000000000ull, 0xc2b34609e3a5dc14ull }, { 1552, 0x000000009e3779b1ull, 0xf320c3de0b1eab67ull },
    { 1649, 0x0000000000000000ull, 0xd004cedef08b501cull }, { 1649, 0x000000009e3779b1ull, 0xd26c59d4578d32e2ull },
    { 1746, 0x0000000000000000ull, 0x2971c6b8b26dcb67ull }, { 1746, 0x000000009e3779b1ull, 0xfd0bdbd97f50a52cull },
    { 1843, 0x0000000000000000ull, 0x0a23fbe54bca92faull }, { 1843, 0x000000009e3779b1ull, 0x95ddeb83526cb960ull },
    { 1940, 0x0000000000000000ull, 0x2eae10d307800b7cull }, { 1940, 0x000000009e3779b1ull, 0x4ba2d93551e4276eull },
    { 2037, 0x0000000000000000ull, 0x4e1ec8207bfbebb7ull }, { 2037, 0x000000009e3779b1ull, 0xffb8a8934dbcaf36ull },
    { 2134, 0x0000000000000000ull, 0xf312a484dfa93afbull }, { 2134, 0x000000009e3779b1ull, 0xe6e1d440c014677eull },
    { 2231, 0x0000000000000000ull, 0x2a9ad19f8c6ace5eull }, { 2231, 0x000000009e3779b1ull, 0x66a740081cae9dfdull },
    { 2328, 0x0000000000000000ull, 0xa97947fa2b0cb6aeull }, { 2328, 0x000000009e3779b1ull, 0x5edb0d23a0fecf0aull },
    { 2425, 0x0000000000000000ull, 0x24a8187187392767ull }, { 2425, 0x000000009e3779b1ull, 0x203794e561e31142ull },
    { 2522, 0x0000000000000000ull, 0xea6d674d75242d35ull }, { 2522, 0x000000009e3779b1ull, 0x7c26f59ae26e1a17ull },
    { 2619, 0x0000000000000000ull, 0x769fd7fdcd4417caull }, { 2619, 0x000000009e3779b1ull, 0x05a60d279bf5899aull },
    { 2716, 0x0000000000000000ull, 0x16a1f0daede1b06cull }, { 2716, 0x000000009e3779b1ull, 0x1aa5b9c6da32e4a7ull },
    { 2813, 0x0000000000000000ull, 0xa6044d50ee325e05ull }, { 2813, 0x000000009e3779b1ull, 0x665086679ae7008dull },
    { 2910, 0x0000000000000000ull, 0xc3a953bd15193838ull }, { 2910, 0x000000009e3779b1ull, 0x18644dd76f0e9424ull },
    { 3007, 0x0000000000000000ull, 0x20fcc612a8b93ae1ull }, { 3007, 0x000000009e3779b1ull, 0x25a3e2d9f16c7fa2ull },
    { 3104, 0x0000000000000000ull, 0xb80f47f900e36643ull }, { 3104, 0x000000009e3779b1ull, 0x3b5475f93339cf0full },
    { 3201, 0x0000000000000000ull, 0xe97fb9081a34f05eull }, { 3201, 0x000000009e3779b1ull, 0xf2b5ef77efee2cb6ull },
    { 3298, 0x0000000000000000ull, 0xc4d09de8c0babd8bull }, { 3298, 0x000000009e3779b1ull, 0xc294f8f677e3de51ull },
    { 3395, 0x0000000000000000ull, 0x953ae6548c75295aull }, { 3395, 0x000000009e3779b1ull, 0x795ec3327bc0d54dull },
    { 3492, 0x0000000000000000ull, 0xfda9b2dbf6ab2656ull }, { 3492, 0x000000009e3779b1ull, 0x2e6030fc5467ff32ull },
    { 3589, 0x0000000000000000ull, 0xbd99836324de5c7cull }, { 3589, 0x000000009e3779b1ull, 0x88258b1e5e330ed1ull },
    { 3686, 0x0000000000000000ull, 0x8028658d7fe5bad3ull }, { 3686, 0x000000009e3779b1ull, 0x48c8d3c29c5f2979ull },
    { 3783, 0x0000000000000000ull, 0xbf7f5ed284fce6abull }, { 3783, 0x000000009e3779b1ull, 0xc5ef1c16ef49b92cull },
    { 3880, 0x0000000000000000ull, 0x924b33f9e207d662ull }, { 3880, 0x000000009e3779b1ull, 0x79c5ff639d5fc2a7ull },
    { 3977, 0x0000000000000000ull, 0x1ebe45fa4e08afd5ull }, { 3977, 0x000000009e3779b1ull, 0x326ab719f17cb03bull },
    { 4074, 0x0000000000000000ull, 0x548410f24a4a46c6ull }, { 4074, 0x000000009e3779b1ull, 0xcf161a4407045d93ull },
    { 4095, 0x0000000000000000ull, 0xf7cfaaa03be2abf0ull }, { 4095, 0x000000009e3779b1ull, 0x6a128f7f02591e57ull },
    { 4096, 0x0000000000000000ull, 0xab77f4af85f4e70bull }, { 4096, 0x000000009e3779b1ull, 0xcb8b60cba513125dull },
    { 4097, 0x0000000000000000ull, 0xf617de30f1c0abb6ull }, { 4097, 0x000000009e3779b1ull, 0x10c7d31644c76787ull },
    { 4159, 0x0000000000000000ull, 0xb291c2e614cf5684ull }, { 4159, 0x000000009e3779b1ull, 0x3a9bf57dff788781ull },
    { 4160, 0x0000000000000000ull, 0xeee6a4e2ac952a5eull }, { 4160, 0x000000009e3779b1ull, 0xa4cb59e19d6a35f9ull },
    };

    juce::File scratchFolder (const char* name)
    {
        auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory)
                          .getChildFile ("agate-formats-tests")
                          .getChildFile (juce::String (name) + "-" + juce::String::toHexString (juce::Random::getSystemRandom().nextInt64()));
        folder.createDirectory();
        return folder;
    }
} // namespace

TEST_CASE ("Fingerprint: XXH64 matches xxHash's published test vectors", "[formats][fingerprint]")
{
    const auto buffer = sanityBuffer (65536);

    for (const auto& v : vectors)
    {
        INFO ("length " << v.length << ", seed " << v.seed);
        CHECK (xxh64 (buffer.data(), v.length, v.seed) == v.hash);
    }

    // The three values src/formats/NOTES.md quotes.
    CHECK (toHex (xxh64 (nullptr, 0)) == "ef46db3751d8e999");
    CHECK (toHex (xxh64 ("abc", 3)) == "44bc2cf5ad770999");
    CHECK (toHex (xxh64 (buffer.data(), buffer.size())) == "b1f497aae57dea9d");
}

TEST_CASE ("Fingerprint: streaming in any split equals the one-shot hash", "[formats][fingerprint]")
{
    const auto buffer = sanityBuffer (4096 + 77);
    std::mt19937 rng (3);

    for (int trial = 0; trial < 500; ++trial)
    {
        const auto size = std::uniform_int_distribution<size_t> (0, buffer.size()) (rng);
        const auto seed = (std::uint64_t) rng() * rng();
        Xxh64 hash (seed);

        for (size_t at = 0; at < size;)
        {
            const auto n = std::min (size - at, std::uniform_int_distribution<size_t> (0, 70) (rng));
            hash.update (buffer.data() + at, n);
            at += n;
        }

        CHECK (hash.digest() == xxh64 (buffer.data(), size, seed));
    }
}

TEST_CASE ("Fingerprint: hex is 16 lowercase digits and parses back", "[formats][fingerprint]")
{
    CHECK (toHex (0) == "0000000000000000");
    CHECK (toHex (0xffffffffffffffffull) == "ffffffffffffffff");
    CHECK (toHex (0x0123456789abcdefull) == "0123456789abcdef");
    CHECK (fromHex ("0123456789ABCDEF") == 0x0123456789abcdefull);
    CHECK (fromHex ("ffffffffffffffff") == 0xffffffffffffffffull);
    CHECK_FALSE (fromHex ("123").has_value());
    CHECK_FALSE (fromHex ("0123456789abcdeg").has_value());
    CHECK_FALSE (fromHex ("0123456789abcdef0").has_value());
    CHECK_FALSE (fromHex ("-123456789abcdef").has_value());
}

TEST_CASE ("Fingerprint: size plus XXH64 over the first and the last 64 KiB, never overlapping", "[formats][fingerprint]")
{
    const auto folder = scratchFolder ("fingerprint");
    const auto bytes = sanityBuffer (3 * 65536 + 123);

    for (const size_t size : { (size_t) 0, (size_t) 1, (size_t) 1000, (size_t) 65535, (size_t) 65536, (size_t) 65537,
                               (size_t) 100000, (size_t) 131072, (size_t) 131073, bytes.size() })
    {
        INFO ("size " << size);
        const auto file = folder.getChildFile ("f" + juce::String ((int) size));
        // replaceWithData deletes the file for zero bytes.
        REQUIRE ((size == 0 ? file.create().wasOk() : file.replaceWithData (bytes.data(), size)));

        // The rule written out: the head, then the last min (64 KiB, size − 64 KiB) bytes.
        const auto head = std::min<size_t> (size, 65536);
        const auto tail = std::min<size_t> (size - head, 65536);
        std::vector<unsigned char> expected (bytes.begin(), bytes.begin() + (long) head);
        expected.insert (expected.end(), bytes.begin() + (long) (size - tail), bytes.begin() + (long) size);

        const auto f = fingerprintOf (file);
        REQUIRE (f.has_value());
        CHECK (f->size == (std::int64_t) size);
        CHECK (f->xxh64 == xxh64 (expected.data(), expected.size()));
    }

    // Two takes of equal length that start with the same silence differ by their tails.
    std::vector<unsigned char> a (200000, 0), b (200000, 0);
    a.back() = 1;
    b.back() = 2;
    REQUIRE (folder.getChildFile ("a").replaceWithData (a.data(), a.size()));
    REQUIRE (folder.getChildFile ("b").replaceWithData (b.data(), b.size()));
    CHECK (fingerprintOf (folder.getChildFile ("a")) != fingerprintOf (folder.getChildFile ("b")));

    CHECK_FALSE (fingerprintOf (folder.getChildFile ("missing")).has_value());
    CHECK_FALSE (fingerprintOf (folder).has_value());
    folder.deleteRecursively();
}

// The whole table, given as lines "length seed hash" (decimal) in AGATE_XXH64_VECTORS.
TEST_CASE ("Fingerprint: XXH64 matches every vector of a full table", "[.vectors]")
{
    const juce::File table (juce::SystemStats::getEnvironmentVariable ("AGATE_XXH64_VECTORS", {}));
    REQUIRE (table.existsAsFile());

    const auto buffer = sanityBuffer (65536);
    int checked = 0, failed = 0;

    for (const auto& line : juce::StringArray::fromLines (table.loadFileAsString()))
    {
        const auto fields = juce::StringArray::fromTokens (line, " ", {});
        if (fields.size() != 3)
            continue;

        const auto length = (size_t) fields[0].getLargeIntValue();
        const auto seed = (std::uint64_t) std::stoull (fields[1].toStdString());
        const auto hash = (std::uint64_t) std::stoull (fields[2].toStdString());
        ++checked;
        failed += xxh64 (buffer.data(), length, seed) == hash ? 0 : 1;
    }

    INFO ("checked " << checked << ", failed " << failed);
    CHECK (failed == 0);
    CHECK (checked > 0);
    WARN ("XXH64 vectors checked: " << checked << ", failed: " << failed);
}
