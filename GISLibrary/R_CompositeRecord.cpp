#include "stdafx.h"
#include "DebugOutput.h"
#include "R_CompositeRecord.h"
#include "DRDirectoryInfo.h"
#include "F_CCOC.h"
#include "F_CUCO.h"
#include "F_INAS.h"
#include "CUCO.h"

R_CompositeRecord::R_CompositeRecord(void)
{
	m_ccid.m_name.RCNM = 125;
}

R_CompositeRecord::R_CompositeRecord(const R_CompositeRecord& other) : R_VectorRecord(other)
{
	m_ccid = other.m_ccid;
	if (other.m_ccoc)
		m_ccoc = new F_CCOC(*other.m_ccoc);
	for (const auto& iter : other.m_cuco)
	{
		F_CUCO* cont = new F_CUCO(*iter);
		m_cuco.push_back(cont);
	}
}

R_CompositeRecord::~R_CompositeRecord(void)
{
	delete m_ccoc;

	for (auto itor = m_inas.begin(); itor != m_inas.end(); itor++)
	{
		delete *itor;
	}

	for (auto itor = m_cuco.begin(); itor != m_cuco.end(); itor++)
	{
		delete *itor;
	}
}

R_CompositeRecord R_CompositeRecord::operator=(const R_CompositeRecord& other)
{
	if (m_ccoc)
	{
		delete m_ccoc;
		m_ccoc = nullptr;
	}

	for (auto& iter : m_cuco)
	{
		if (iter)
		{
			delete iter;
			iter = nullptr;
		}
	}
	m_cuco.clear();

	R_VectorRecord::operator=(other);

	m_ccid = other.m_ccid;
	if (other.m_ccoc)
		m_ccoc = new F_CCOC(*other.m_ccoc);
	for (const auto& iter : other.m_cuco)
	{
		F_CUCO* cont = new F_CUCO(*iter);
		m_cuco.push_back(cont);
	}

	return *this;
}

bool R_CompositeRecord::ReadRecord(DRDirectoryInfo *dir, std::uint8_t*& buf)
{
	int i = 0;
	for(i = 0; i < dir->m_count; i++)
	{
		if (strcmp(dir->GetDirectory(i)->tag, "CCID") == 0)
		{
			m_ccid.ReadField(buf);
		}
		else if (strcmp(dir->GetDirectory(i)->tag, "INAS") == 0)
		{
			F_INAS* inas = new F_INAS();

			inas->ReadField(buf);

			m_inas.push_back(inas);
		}
		else if (strcmp(dir->GetDirectory(i)->tag, "CCOC") == 0)
		{
			if (nullptr == m_ccoc)
			{
				m_ccoc = new F_CCOC();
			}

			m_ccoc->ReadField(buf);
		}
		else if(strcmp(dir->GetDirectory(i)->tag, "CUCO") == 0)
		{
			F_CUCO* cuco = new F_CUCO();
			cuco->ReadField(buf);
			m_cuco.push_back(cuco);
		}
		else
		{
			buf += dir->GetDirectory(i)->length;
		}
		
		if (*(buf++) != 0x1E)
		{
			GISLibrary::DebugOutput(L"terminator error\n");
		}
	}
	return true;
}

bool R_CompositeRecord::WriteRecord(s100::io::BinaryWriter* file)
{
	directory.clear();

	// Set directory
	int fieldOffset = 0;
	int fieldLength = m_ccid.GetFieldLength();
	Directory dir("CCID", fieldLength, fieldOffset);
	directory.push_back(dir);
	fieldOffset += fieldLength;

	for (auto i = m_inas.begin(); i != m_inas.end(); i++)
	{
		fieldLength = (*i)->GetFieldLength();
		Directory _dir("INAS", fieldLength, fieldOffset);
		directory.push_back(_dir);
		fieldOffset += fieldLength;
	}

	if (m_ccoc)
	{
		fieldLength = m_ccoc->GetFieldLength();
		Directory _dir("CCOC", fieldLength, fieldOffset);
		directory.push_back(_dir);
		fieldOffset += fieldLength;
	}

	for (auto i = m_cuco.begin(); i != m_cuco.end(); i++)
	{
		fieldLength = (*i)->GetFieldLength();
		Directory _dir("CUCO", fieldLength, fieldOffset);
		directory.push_back(_dir);
		fieldOffset += fieldLength;
	}

	int totalFieldSize = fieldOffset;

	// Set leader
	SetLeader(totalFieldSize, false);
	leader.SetAsDR();
	leader.WriteLeader(file);

	// Write directory
	WriteDirectory(file);

	// Write field area
	m_ccid.WriteField(file);

	for (auto i = m_inas.begin(); i != m_inas.end(); i++)
	{
		(*i)->WriteField(file);
	}

	if (m_ccoc)
	{
		m_ccoc->WriteField(file);
	}

	for (auto i = m_cuco.begin(); i != m_cuco.end(); i++)
	{
		(*i)->WriteField(file);
	}

	return true;
}

RecordName R_CompositeRecord::GetRecordName()
{
	return m_ccid.m_name;
}

int R_CompositeRecord::GetRCID()
{
	return m_ccid.m_name.RCID;
}

std::string R_CompositeRecord::GetRCIDasString(std::string prefix)
{
	return prefix + pugi::as_utf8(GetRCIDasWstring());
}

std::wstring R_CompositeRecord::GetRCIDasWstring() 
{
	return std::to_wstring(GetRCID());
}

void R_CompositeRecord::SetRCID(int rcid)
{
	m_ccid.m_name.RCID = rcid;
}

void R_CompositeRecord::InsertCurve(int rcnm, int rcid, int ornt)
{
	if (m_cuco.size() == 0)
	{
		m_cuco.push_back(new F_CUCO);
	}

	m_cuco.front()->m_arr.push_back(new CUCO(rcnm, rcid, ornt));
}

std::vector<CUCO*> R_CompositeRecord::GetAllCUCO()
{
	std::vector<CUCO*> result;

	for (auto i = m_cuco.begin(); i != m_cuco.end(); i++) {
		auto cuco = *i;
		for (auto j = cuco->m_arr.begin(); j != cuco->m_arr.end(); j++) {
			result.push_back(*j);
		}
	}

	return result;
}

