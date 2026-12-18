#include <string>
static bool correctClass=true;
static bool isLupus(void*){return correctClass;}
alignas(16) static Byte a[0x900],b[0x900],row[0x100];
static int calls,stock;
static void reportPair(){}
int wmain(int argc,wchar_t** argv){
    if(argc==2){
        HANDLE file=CreateFileW(argv[1],GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,0,nullptr);
        assert(file!=INVALID_HANDLE_VALUE);
        HANDLE image=CreateFileMappingW(file,nullptr,PAGE_READONLY|SEC_IMAGE_NO_EXECUTE,0,0,nullptr);
        assert(image);
        auto view=static_cast<Byte*>(MapViewOfFile(image,FILE_MAP_READ,0,0,0));
        assert(view && compatible(view));
        // Test the actual prologue in an isolated buffer, never execute game code.
        auto target=VirtualAlloc(nullptr,4096,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE);
        assert(target);
        memcpy(target,view+0x3b3d30,64);
        assert(MH_Initialize()==MH_OK);
        assert(MH_CreateHook(target,&fire,nullptr)==MH_OK);
        assert(MH_EnableHook(target)==MH_OK);
        assert(MH_Uninitialize()==MH_OK);
        assert(!memcmp(target,view+0x3b3d30,64));
        VirtualFree(target,0,MEM_RELEASE);
        UnmapViewOfFile(view);
        CloseHandle(image);
        CloseHandle(file);
    }
    for(auto id:{L"0000",L"0001",L"0002",L"0103",L"0104",L"0105",L"0206",L"0207",L"0208",L"0309",L"0310"}){
        auto path=L"/Game/Product/Weapon/WAS/WAS51_"+std::wstring(id,2)+L"/WPA_WAS51_"+id+L".WPA_WAS51_"+id+L"_C";
        assert(lupus(path));
        path[29]=L'9';
        assert(!lupus(path));
    }
    int pawn,guest;
    local=&pawn;
    for(auto w:{a,b}){
        field<void*>(w,0x98)=&pawn;
        field<void*>(w,0x640)=row;
    }
    row[0x68]=4;
    field<int>(row,0x74)=250;
    a[0x668]=3;b[0x668]=4;
    partner=[](void*)->void*{return b;};
    alternating=[](void*,void*,float,int){++stock;return true;};
    paired=[](void*,void*,float dt,int event){assert(dt==.01f && event==7);++calls;return true;};
    auto step=[&]{return fire(a,&pawn,.01f,7);};
    a[0x68c]=1;
    assert(!step());
    field<int>(a,0x6d4)=field<int>(b,0x6d4)=2;
    field<float>(a,0x6dc)=.09f;
    a[0x68c]=0;
    assert(step() && field<float>(b,0x6dc)==.09f && calls==2 && !stock);
    fire(a,&guest,.01f,7);
    correctClass=false;step();correctClass=true;
    a[0x668]=0;step();a[0x668]=3;
    row[0x68]=1;step();row[0x68]=4;
    field<int>(b,0x688)=1;step();field<int>(b,0x688)=0;
    b[0x6f0]=1;step();b[0x6f0]=0;
    field<void*>(b,0x98)=&guest;step();
    assert(stock==7 && calls==2);
}
