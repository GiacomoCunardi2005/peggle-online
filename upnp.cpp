// UPnP port mapping on the host's router via the Windows NAT API (natupnp.h).
// Returns 1 and the public IP on success, 0 if the router/OS doesn't support it.
//
// Only used when the Cloudflare tunnel is off (tunnel=0 in peggle-online.ini): then the guest connects
// straight to the host's public IP, and the router must forward the port. UPnP is the protocol many home
// routers offer for exactly that. It is C++ because the Windows API for it is a set of COM objects.
#include <winsock2.h>
#include <windows.h>
#if __has_include(<natupnp.h>)
#include <natupnp.h>
#else   // MinGW headers (Zig) lack natupnp.h: the three interfaces used here, same method order as the SDK
#include <oleauto.h>
struct IStaticPortMapping : public IDispatch {
    virtual HRESULT STDMETHODCALLTYPE get_ExternalIPAddress(BSTR *) = 0;
};
struct IStaticPortMappingCollection : public IDispatch {
    virtual HRESULT STDMETHODCALLTYPE get__NewEnum(IUnknown **) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Item(long, BSTR, IStaticPortMapping **) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Count(long *) = 0;
    virtual HRESULT STDMETHODCALLTYPE Remove(long, BSTR) = 0;
    virtual HRESULT STDMETHODCALLTYPE Add(long, BSTR, long, BSTR, VARIANT_BOOL, BSTR, IStaticPortMapping **) = 0;
};
struct IUPnPNAT : public IDispatch {
    virtual HRESULT STDMETHODCALLTYPE get_StaticPortMappingCollection(IStaticPortMappingCollection **) = 0;
};
static const CLSID CLSID_UPnPNAT = { 0xae1e00aa, 0x3fd5, 0x403c, { 0x8a, 0x27, 0x2b, 0xbd, 0xc3, 0x0c, 0xd0, 0xe1 } };
static const IID IID_IUPnPNAT   = { 0xb171c812, 0xcc76, 0x485a, { 0x94, 0xd8, 0xb6, 0xb3, 0xa2, 0x79, 0x4e, 0x99 } };
#endif

// extern "C": callable from mod.c under its plain C name.
// Steps: our LAN address (first address of this PC's name) -> the router's list of static port
// mappings (null when there is no UPnP router) -> remove any old mapping for the port -> add
// "TCP <port> -> this PC:<port>" -> read the router's public IP to show the friend. COM strings are BSTRs.
extern "C" int upnp_map(int port, char *ext_ip, int ext_len) {
    int ok = 0;
    CoInitializeEx(0, COINIT_MULTITHREADED);
    IUPnPNAT *nat = 0; IStaticPortMappingCollection *maps = 0; IStaticPortMapping *map = 0;
    char host[256]; struct hostent *he; wchar_t local[64];
    if (gethostname(host, sizeof host) || !(he = gethostbyname(host))) return 0;
    MultiByteToWideChar(CP_ACP, 0, inet_ntoa(*(struct in_addr *)he->h_addr_list[0]), -1, local, 64);
    if (SUCCEEDED(CoCreateInstance(CLSID_UPnPNAT, 0, CLSCTX_ALL, IID_IUPnPNAT, (void **)&nat)) &&
        SUCCEEDED(nat->get_StaticPortMappingCollection(&maps)) && maps) {   // maps == 0: no UPnP router
        BSTR proto = SysAllocString(L"TCP"), desc = SysAllocString(L"Peggle Online"), lc = SysAllocString(local);
        maps->Remove(port, proto);
        if (SUCCEEDED(maps->Add(port, proto, port, lc, VARIANT_TRUE, desc, &map)) && map) {
            BSTR ip = 0;
            if (SUCCEEDED(map->get_ExternalIPAddress(&ip)) && ip) {
                WideCharToMultiByte(CP_ACP, 0, ip, -1, ext_ip, ext_len, 0, 0);
                SysFreeString(ip);
            }
            ok = 1;
        }
        SysFreeString(proto); SysFreeString(desc); SysFreeString(lc);
    }
    if (map) map->Release();
    if (maps) maps->Release();
    if (nat) nat->Release();
    return ok;
}
