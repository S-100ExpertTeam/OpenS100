#pragma once 

 

class S101App;  

#include "MarineDriverS101_API.h" 

#include <string> 

class MarineDriverS101_API MarineDriverS101 

{ 

private: 

 

S101App* m_pTheApp = nullptr; 

bool m_IsInitMarineDriverS101 = false; 

 

public: 

explicit MarineDriverS101(const std::wstring& settingsFilePath); 

~MarineDriverS101(); 

 

 

bool IsInitialized() const; 

 

bool RunS101MarineDriver(double lonMin, double latMin, double lonMax, double latMax, unsigned char* pTextureOut); 

}; 
