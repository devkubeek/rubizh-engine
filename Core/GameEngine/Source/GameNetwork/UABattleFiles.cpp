// UA build: do two players have the same files of the match? (UABattleFiles.h)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/ArchiveFileSystem.h"
#include "Common/crc.h"
#include "Common/file.h"
#include "Common/FileSystem.h"
#include "GameNetwork/UABattleFiles.h"

#include <algorithm>
#include <cstdio>
#include <string>

namespace
{
	UnsignedInt read()
	{
		File *file = TheFileSystem ? TheFileSystem->openFile("Data\\UAFiles.txt", File::READ | File::BINARY) : nullptr;
		if (!file)
			return 0;
		const Int size = file->size();
		std::string text(size > 0 ? size : 0, '\0');
		if (size > 0 && file->read(&text[0], size) != size)
			text.clear();
		file->close();

		UnsignedInt id = 0;
		CRC wrong;
		Bool changed = FALSE;
		for (size_t at = 0; at < text.size(); )
		{
			const size_t end = std::min(text.find('\n', at), text.size());
			const std::string row = text.substr(at, end - at);
			at = end + 1;
			char name[128];
			UnsignedInt bytes = 0;
			if (sscanf(row.c_str(), "battle %x", &id) == 1)
				continue;
			if (sscanf(row.c_str(), "archive %127s %u", name, &bytes) != 2)
				continue;
			const UnsignedInt here = TheArchiveFileSystem->uaArchiveSize(name);
			if (here == bytes)
				continue;
			changed = TRUE;
			wrong.computeCRC(name, (Int)strlen(name));
			wrong.computeCRC(&here, sizeof(here));
			fprintf(stderr, "[UA] archive %s of the match: %u bytes, the list says %u\n", name, here, bytes);
		}
		if (changed)
			id ^= wrong.get() | 1;
		return id ? id : 1;
	}
}

UnsignedInt UABattleFiles_id()
{
	static const UnsignedInt s_id = read();
	return s_id;
}
