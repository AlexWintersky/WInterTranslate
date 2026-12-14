#pragma once
struct Variant {
    const wchar_t *key,*name,*size,*hash;
    unsigned enc,dec;
    unsigned installedMB;
};
inline constexpr Variant variants[]={
    {L"tiny",L"Tiny",L"76 MB",L"65147644a518d12f04e32d6f3b26facc3f8dd46e5390956a9424a650c0ce22b9",1,1,255},
    {L"base",L"Base",L"145 MB",L"ed3a0b6b1c0edf879ad9b11b1af5a0e6ab5db9205f891f668f8b0e6c6326e34e",1,1,410},
    {L"small",L"Small",L"484 MB",L"9ecf779972d90ba49c06d968637d720dd632c55bbf19d441fb42bf17a411e794",1,1,1127},
    {L"medium",L"Medium",L"1,53 GB",L"345ae4da62f9b3d59415adc60127b97c714f32e89e936602e85993674d08dcb1",2,2,3300},
    {L"large-v3-turbo",L"Turbo",L"1,62 GB",L"aff26ae408abcba5fbf8813c21e62b0941638c5f6eebfb145be0c9839262a19a",3,1,3550},
    {L"large-v3",L"Large v3",L"3,09 GB",L"e5b1a55b89c1367dacf97e3e19bfd829a01529dbfdeefa8caeb59b3f1b81dadb",3,3,6500},
};
