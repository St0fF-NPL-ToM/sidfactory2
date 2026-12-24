#pragma once

#include "runtime/editor/datasources/datasource_sequence.h"
#include <vector>

namespace Editor
{
	class DataCopySequence
	{
	  public:
		DataCopySequence();
		DataCopySequence( const DataSourceSequence& inDataSource );

		~DataCopySequence();

		unsigned int GetEventCount() const;
		const Event& operator[]( unsigned int inIndex ) const;

	  private:
		unsigned int m_EventCount;
		Event*		 m_Events;
	};


	class DataCopySequenceEvents
	{
	  public:
		DataCopySequenceEvents();
		DataCopySequenceEvents( const std::vector< Event >& inSequenceEventsList );

		~DataCopySequenceEvents();

		unsigned int GetEventCount() const;
		const Event& operator[]( unsigned int inIndex ) const;

	  private:
		unsigned int m_EventCount;
		Event*		 m_Events;
	};
} // namespace Editor
