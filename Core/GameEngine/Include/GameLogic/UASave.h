// UA build: lists of plain values into a saved match and back. Only for values without pointers.
// Used inside PartitionManager::xfer, which keeps the number of the version.

#pragma once

#include <map>
#include <set>
#include <type_traits>
#include <vector>

#include "Common/Xfer.h"

template <class T> void UASave_value( Xfer *xfer, T& value )
{
	static_assert(std::is_trivially_copyable<T>::value, "only plain values");
	xfer->xferUser(&value, (Int)sizeof(T));
}

template <class T> void UASave_list( Xfer *xfer, std::vector<T>& list )
{
	Int count = (Int)list.size();
	xfer->xferInt(&count);
	if (xfer->getXferMode() == XFER_LOAD)
		list.assign((size_t)count, T());
	for (T& value : list)
		UASave_value(xfer, value);
}

template <class K, class T> void UASave_map( Xfer *xfer, std::map<K, T>& map )
{
	std::vector<K> keys;
	std::vector<T> values;
	for (const auto& of : map)
	{
		keys.push_back(of.first);
		values.push_back(of.second);
	}
	UASave_list(xfer, keys);
	UASave_list(xfer, values);
	if (xfer->getXferMode() != XFER_LOAD)
		return;
	map.clear();
	for (size_t i = 0; i < keys.size(); ++i)
		map[keys[i]] = values[i];
}

template <class K> void UASave_set( Xfer *xfer, std::set<K>& set )
{
	std::vector<K> keys(set.begin(), set.end());
	UASave_list(xfer, keys);
	if (xfer->getXferMode() == XFER_LOAD)
		set = std::set<K>(keys.begin(), keys.end());
}
