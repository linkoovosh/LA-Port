constexpr Arm arms[]={
    {"stock","mage",0x304787e5u,"modmee_imp_wc_ab_o_a2d81a7030ef5500_fr1",0xcc2c52b1d8a3cbe5ULL,"mageO.dds",0x06892ff5u,0x2e67967223889f9dULL,0x00000000u},
    {"vest","mage",0x304787e5u,"modmee_imp_wc_ab_o_a2d81a7030ef5500_fr1",0xcc2c52b1d8a3cbe5ULL,"mageO.dds",0x06892ff5u,0xa78721bb49dcbe80ULL,0x00000000u},
    {"chip","mage",0x304787e5u,"modmee_imp_wc_ab_o_a2d81a7030ef5500_fr1",0xcc2c52b1d8a3cbe5ULL,"mageO.dds",0x06892ff5u,0x2e67967223889f9dULL,0x2247d55eu},
    {"A","human",0x34a13b3du,"modmee_imp_wc_ab_a_07b096c30e0d1382_fr1",0xf27cf7fb549981cbULL,"mageA.dds",0x02acd9f7u,0x0000000000000000ULL,0x00000000u},
    {"B","knight",0x43655762u,"modmee_imp_wc_ab_b_d752ad7a7d70f965_fr1",0x036014ffcef19f10ULL,"mageB.dds",0xf9686cc3u,0x0000000000000000ULL,0x00000000u},
    {"O","mage",0x304787e5u,"modmee_imp_wc_ab_o_a2d81a7030ef5500_fr1",0xcc2c52b1d8a3cbe5ULL,"mageO.dds",0x06892ff5u,0x0000000000000000ULL,0x00000000u},
    {"ava-private-ttPF","ava",0xb9db91e2u,"modmee_imp_wc_ava_74d097df3fad12b4_fr1",0x19c9ef7eae9f067bULL,"ava.dds",0xdbffc2d9u,0xf384279da9537130ULL,0x00000000u},
    {"ava","ava",0xb9db91e2u,"modmee_imp_wc_ava_74d097df3fad12b4_fr1",0x19c9ef7eae9f067bULL,"ava.dds",0xdbffc2d9u,0x0000000000000000ULL,0x00000000u},
    {"avastockbc7","ava",0xb9db91e2u,"modmee_imp_wc_ava_74d097df3fad12b4_fr1",0x19c9ef7eae9f067bULL,"ava.dds",0xdbffc2d9u,0xf4840ef42714d070ULL,0x00000000u},
    {"avabars","ava",0xb9db91e2u,"modmee_imp_wc_ava_74d097df3fad12b4_fr1",0x19c9ef7eae9f067bULL,"ava.dds",0xdbffc2d9u,0xb3cea4c5063a8328ULL,0x00000000u},
    {"avaatlas","ava",0xb9db91e2u,"modmee_imp_wc_ava_74d097df3fad12b4_fr1",0x19c9ef7eae9f067bULL,"ava.dds",0xdbffc2d9u,0xd26c8c23528a0358ULL,0x00000000u},
};

Arm batch[]={
    {"ava","arm3",0xf38061e7u,"modmee_imp_wc_i39s_0b920977dfc70507_fr1",0x17a144f1832a2dffULL,"ava.dds",0xdbffc2d9u,0xf384279da9537130ULL,0x00000000u},
    {"ava","arm4",0xf268b5c9u,"modmee_imp_wc_i39s_f7bff4ca2b95abe3_fr1",0x34001e4735b1f8d8ULL,"ava.dds",0xdbffc2d9u,0xf384279da9537130ULL,0x00000000u},
};
constexpr unsigned limit11=sizeof(batch)/sizeof(batch[0]);
unsigned leg11=0;
const Arm& current11(){return batch[leg11];}

struct Profile32 {const char* stem;uint32_t kit;uint64_t mesh[3],keys[5],combined;};
#include "slot_profiles.inc"
unsigned index32=99;
std::filesystem::path path32;
