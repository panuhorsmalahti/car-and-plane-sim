// Generated from the physical MCP by Tools/Art/cockpit.py.
#pragma once
#include "CoreMinimal.h"

struct FMcpControl { const TCHAR* Name; FVector Position; bool Rotary; };
inline const FMcpControl McpControls[] =
{
    {TEXT("CRS L"),{1479.4304,-32.7600,133.0971},true},
    {TEXT("CRS R"),{1479.4304,32.7600,133.0971},true},
    {TEXT("N1 SET"),{1479.7140,-22.6200,133.0471},true},
    {TEXT("IAS"),{1479.5721,-16.1460,133.0721},true},
    {TEXT("HDG"),{1479.6431,-5.3040,133.0596},true},
    {TEXT("ALT"),{1479.5721,4.4460,133.0721},true},
    {TEXT("VS"),{1479.6431,13.7280,133.0596},true},
    {TEXT("FD L"),{1480.3115,-33.9300,129.3643},false},
    {TEXT("A/T"),{1480.3115,-29.7180,129.3643},false},
    {TEXT("N1"),{1480.3115,-25.5060,129.3643},false},
    {TEXT("SPEED"),{1480.3115,-21.2940,129.3643},false},
    {TEXT("LVL CHG"),{1480.3115,-17.0820,129.3643},false},
    {TEXT("VNAV"),{1480.3115,-12.8700,129.3643},false},
    {TEXT("HDG SEL"),{1480.3115,-8.6580,129.3643},false},
    {TEXT("LNAV"),{1480.3115,-4.4460,129.3643},false},
    {TEXT("VOR LOC"),{1480.3115,-0.2340,129.3643},false},
    {TEXT("APP"),{1480.3115,3.9780,129.3643},false},
    {TEXT("ALT HLD"),{1480.3115,8.1900,129.3643},false},
    {TEXT("V/S"),{1480.3115,12.4020,129.3643},false},
    {TEXT("CMD A"),{1480.3115,16.6140,129.3643},false},
    {TEXT("CMD B"),{1480.3115,20.8260,129.3643},false},
    {TEXT("CWS A"),{1480.3115,25.0380,129.3643},false},
    {TEXT("CWS B"),{1480.3115,29.2500,129.3643},false},
    {TEXT("FD R"),{1480.3115,33.4620,129.3643},false},
};
