#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>
#include <MinHook.h>
#include <cassert>
#include <atomic>
#include <string_view>
#include <cstring>

using Byte=unsigned char;
using Fire=bool(*)(void*,void*,float,int);
using Partner=void*(*)(void*);
static Fire alternating,paired;
static Partner partner;
static std::atomic<void*> local{};
static void* site;

static bool lupus(std::wstring_view path){
    constexpr std::wstring_view root=L"/Game/Product/Weapon/WAS/WAS51_";
    if(!path.starts_with(root)) return false;
    path.remove_prefix(root.size());
    if(path.size()!=34 || path.substr(2,11)!=L"/WPA_WAS51_" ||
       path.substr(17,11)!=L".WPA_WAS51_" || !path.ends_with(L"_C")) return false;
    auto id=path.substr(13,4);
    if(id.substr(0,2)!=path.substr(0,2) || path.substr(28,4)!=id) return false;
    for(auto rank:{L"0000",L"0001",L"0002",L"0103",L"0104",L"0105",
                   L"0206",L"0207",L"0208",L"0309",L"0310"})
        if(id==rank) return true;
    return false;
}

template<class T> static T& field(void* obj,size_t offset){
    return *reinterpret_cast<T*>(static_cast<Byte*>(obj)+offset);
}
static bool isLupus(void*);
static void reportPair();
static bool matches(void* gun,Byte hand){
    if(!gun || field<Byte>(gun,0x668)!=hand ||
       field<Byte>(gun,0x6f0) || field<Byte>(gun,0x6f1)) return false;
    auto row=field<void*>(gun,0x640);
    return row && field<Byte>(row,0x68)==4 && field<int>(row,0x74)==250;
}

static bool fire(void* gun,void* pawn,float dt,int event){
    if(pawn && pawn==local.load() && matches(gun,3) && isLupus(gun)){
        auto other=partner(gun);
        if(matches(other,4) && field<void*>(gun,0x98)==field<void*>(other,0x98) && field<void*>(gun,0x10)==field<void*>(other,0x10)){
            // Both actors are reset by the game's burst start. Never enter
            // midway through a stock alternating burst or advance a stale gun.
            int phase=field<int>(gun,0x6d4);
            if((phase==0 || phase==2 || phase==3) && phase==field<int>(other,0x6d4) &&
               field<int>(gun,0x688)==field<int>(other,0x688)){
                // HighFPSFix adjusts the primary's inter-round timer.
                if(phase==2) field<float>(other,0x6dc)=field<float>(gun,0x6dc);
                // The native paired dispatcher checks shared ammo after the
                // primary fires. Its automatic-fire return is always true.
                reportPair();
                paired(gun,pawn,dt,event);
                return !field<Byte>(gun,0x68c);
            }
        }
    }
    return alternating(gun,pawn,dt,event);
}

static bool compatible(Byte* base){
    auto nt=reinterpret_cast<IMAGE_NT_HEADERS64*>(base+reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
    auto check=[base](size_t offset,std::initializer_list<Byte> bytes){
        return !memcmp(base+offset,bytes.begin(),bytes.size());
    };
    return nt->FileHeader.TimeDateStamp==0x5e0517a6 && nt->OptionalHeader.SizeOfImage==0xfa65000 &&
        check(0x3ae012,{0x80,0x7e,0x68,1,0x4c,0x8d,5,0x53,0x5c,0,0,0x74,7,0x4c,0x8d,5,0x0a,0x5d,0,0}) &&
        check(0x3b3d30,{0x40,0x53,0x57,0x41,0x56,0x48,0x81,0xec,0xa0,0,0,0,0x80,0xb9,0xf1,6,0,0,0}) &&
        check(0x3acbc0,{0xe9,0x1b,0x89,0xce,5}) && check(0x3b3c70,{0xe9,0x4b,0xba,0xce,5}) &&
        check(0x609f722,{0xe8,0x89,0x41,0x31,0xfa,0x48,0x89,0xd9,0xe8,0x91,0xd4,0x30,0xfa}) &&
        check(0x609f743,{0x41,0x83,0xc9,0xff,0x0f,0x28,0xd6,0x48,0x89,0xfa,0x48,0x89,0xf1,0xe8,0x5b,0x41,0x31,0xfa});
}

#ifdef TEST
#include "tests.hpp"
#else
#include <Mod/CppUserModBase.hpp>
#include <DynamicOutput/DynamicOutput.hpp>
#include <UE4SSRuntime.hpp>
#include <Unreal/Hooks/Hooks.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <Unreal/UObject.hpp>
#pragma comment(lib,"user32.lib")
using namespace RC;
using namespace RC::Unreal;
static UObject* reference(UObject* obj,const wchar_t* name){
    if(!obj) return nullptr;
    auto ptr=obj->GetValuePtrByPropertyNameInChain<UObject*>(name);
    return ptr ? *ptr : nullptr;
}
// IsServer includes standalone and listen hosts. Only follow the local controller.
static UObject* localHostPawn(){
    auto pc=reference(UObjectGlobals::FindFirstOf(STR("LocalPlayer")),STR("PlayerController"));
    auto pawn=reference(pc,STR("Pawn"));
    if(!pawn) return nullptr;
    auto lib=UObjectGlobals::StaticFindObject<UObject*>(nullptr,nullptr,STR("/Script/Engine.Default__KismetSystemLibrary"));
    auto fn=lib ? lib->GetFunctionByNameInChain(STR("IsServer")) : nullptr;
    if(!fn) return nullptr;
    struct { UObject* context; bool result; } args{pc,false};
    lib->ProcessEvent(fn,&args);
    return args.result ? pawn : nullptr;
}
#include <Unreal/CoreUObject/UObject/Class.hpp>
static bool isLupus(void* gun){
    try {
        auto cls=static_cast<UObject*>(gun)->GetClassPrivate();
        return cls && lupus(cls->GetPathName());
    } catch(...) {return false;}
}
static void reportPair(){
    static std::atomic_flag seen{};
    if(!seen.test_and_set())
        Output::send<LogLevel::Normal>(STR("[LupusFix] First dual Lupus dispatch.\n"));
}
class LupusFix final: public CppUserModBase {
    Hook::GlobalCallbackId callback{};
    ULONGLONG next{};
public:
    LupusFix(){ModName=STR("LupusFix"); ModVersion=STR("0.1");}
    void on_unreal_init() override {
        auto base=reinterpret_cast<Byte*>(GetModuleHandleW(nullptr));
        if(!compatible(base) || !UE4SSRuntime::IsEngineTickAvailable() || MH_Initialize()!=MH_OK){
            Output::send<LogLevel::Warning>(STR("[LupusFix] Unsupported game or hook environment. Disabled.\n"));
            return;
        }
        partner=reinterpret_cast<Partner>(base+0x3acbc0);
        paired=reinterpret_cast<Fire>(base+0x3b3c70);
        auto target=base+0x3b3d30;
        if(MH_CreateHook(target,&fire,reinterpret_cast<void**>(&alternating))!=MH_OK ||
           MH_EnableHook(target)!=MH_OK){
            MH_Uninitialize();
            Output::send<LogLevel::Warning>(STR("[LupusFix] Fire hook failed.\n"));
            return;
        }
        site=target;
        callback=Hook::RegisterEngineTickPreCallback(
            [this](Hook::TCallbackIterationData<void>&,UEngine*,float,bool){
                auto now=GetTickCount64();
                if(now<next) return;
                next=now+200;
                try {local=localHostPawn();} catch(...) {local=nullptr;}
            },{false,false,STR("LupusFix"),STR("RefreshPawn")});
        Output::send<LogLevel::Normal>(STR("[LupusFix] Paired burst hook ready.\n"));
    }
    ~LupusFix() override {
        if(callback) Hook::UnregisterCallback(callback);
        local=nullptr;
        if(site){MH_DisableHook(site); MH_Uninitialize(); site=nullptr;}
    }
};
extern "C" __declspec(dllexport) CppUserModBase* start_mod(){return new LupusFix;}
extern "C" __declspec(dllexport) void uninstall_mod(CppUserModBase* mod){delete mod;}
#endif
