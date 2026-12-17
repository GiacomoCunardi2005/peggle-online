// UPnP port mapping on the host's router via the Windows NAT API (natupnp.h).
// Returns 1 and the public IP on success, 0 if the router/OS doesn't support it.
#include <winsock2.h>
#include <windows.h>
#include <natupnp.h>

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
