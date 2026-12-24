#pragma once

#include "runtime/editor/datasources/datasource_orderlist.h"
#include <memory>

namespace Editor
{
	bool InsertSequenceIndexInOrderListAtIndex(std::shared_ptr<Editor::DataSourceOrderList>& inOrderList, int inAtOrderListIndex, const Event& inEntryToInsert);
	void HandleOrderListUpdateAfterSequenceSplit(std::shared_ptr<Editor::DataSourceOrderList>& inDataSourceOrderList, unsigned char inSequenceIndex, unsigned char inAddSequenceIndex);
}
