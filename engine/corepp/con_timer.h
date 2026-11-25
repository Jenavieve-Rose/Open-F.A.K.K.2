/*
===========================================================================
Copyright (C) 2015 the OpenMoHAA team

This file is part of OpenMoHAA source code.

OpenMoHAA source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

OpenMoHAA source code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with OpenMoHAA source code; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/
// Open-F.A.K.K.2: openmohaa ships this file without a notice; the one its
// other files carry, the project's licence (GPL v2 or later), is added here.

#include "../corepp/class.h"

class con_timer : public Class
{
public:
    class Element
    {
    public:
        Class *obj;
        int    inttime;
    };

private:
    Container<con_timer::Element> m_Elements;
    bool                          m_bDirty;
    int                           m_inttime;

public:
    con_timer();

    void AddElement(Class *e, int inttime);
    void RemoveElement(Class *e);

    Class *GetNextElement(int& foundTime);

    void SetDirty(void);
    bool IsDirty(void);
    void SetTime(int inttime);

#if defined(ARCHIVE_SUPPORTED)
    static void ArchiveElement(class Archiver& arc, Element *e);
    void        Archive(class Archiver       &arc) override;
#endif
};

inline void con_timer::SetDirty(void)
{
    m_bDirty = true;
};

inline bool con_timer::IsDirty(void)
{
    return m_bDirty;
};

inline void con_timer::SetTime(int inttime)
{
    m_inttime = inttime;
    m_bDirty  = true;
}
