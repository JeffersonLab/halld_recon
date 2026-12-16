// $Id$
//
// Created June 10, 2014  David Lawrence

#include <algorithm>
#include <csignal>
#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include <DAQ/HDEVIO.h>

using namespace std;

void ParseCommandLineArguments(int narg, char* argv[]);
void Usage(void);
void ctrlCHandle(int x);
void Process(unsigned int &NEvents, unsigned int &NEvents_read);

vector<string> INFILENAMES;
string OUTFILENAME;
int QUIT = 0;
unsigned int EVENTS_TO_SKIP = 0;
unsigned int EVENTS_TO_KEEP = 1;
unsigned int SPECIFIC_OFFSET_TO_KEEP = 0;
unsigned int SPECIFIC_EVENT_TO_KEEP = 0;
unsigned int BUFFER_SIZE = 20000000;

namespace {

const uint32_t MAX_OUTPUT_BLOCK_WORDS = 250 * 1024;
const uint32_t MAX_EVENTS_PER_BLOCK = 100;

class EVIOOutputWriter {
public:
	explicit EVIOOutputWriter(const string &filename)
		: output(filename, ios::out | ios::binary)
	{
	}

	bool IsOpen() const { return output.is_open(); }

	bool WriteEvent(const uint32_t *event, uint32_t event_words, bool swap_needed)
	{
		if(event_words == 0) return false;

		if(event_count > 0 &&
		   (swap_needed != output_swap_needed ||
		    event_count >= MAX_EVENTS_PER_BLOCK ||
		    event_words > MAX_OUTPUT_BLOCK_WORDS - 8 - events.size())) {
			if(!Flush()) return false;
		}

		if(event_count == 0) output_swap_needed = swap_needed;
		events.insert(events.end(), event, event + event_words);
		++event_count;

		if(events.size() + 8 > MAX_OUTPUT_BLOCK_WORDS ||
		   event_count >= MAX_EVENTS_PER_BLOCK) {
			return Flush();
		}
		return true;
	}

	bool Close()
	{
		if(closed) return output.good();
		if(!Flush()) return false;
		if(!WriteBlockHeader(0, 0, output_swap_needed)) return false;
		output.close();
		closed = true;
		return output.good();
	}

private:
	bool WriteBlockHeader(uint32_t payload_words, uint32_t count, bool swap_needed)
	{
		// Preserve event bytes verbatim and write the enclosing block in their byte order.
		uint32_t header[8] = {
			8 + payload_words,
			++block_number,
			8,
			count,
			0,
			0x00060004,
			0,
			0xc0da0100
		};
		if(swap_needed) {
			for(uint32_t &word : header) word = swap32(word);
		}
		output.write(reinterpret_cast<const char*>(header), sizeof(header));
		return output.good();
	}

	bool Flush()
	{
		if(event_count == 0) return true;
		if(!WriteBlockHeader(static_cast<uint32_t>(events.size()), event_count,
		                     output_swap_needed)) {
			return false;
		}
		output.write(reinterpret_cast<const char*>(events.data()),
		             static_cast<streamsize>(events.size() * sizeof(uint32_t)));
		if(!output.good()) return false;
		events.clear();
		event_count = 0;
		return true;
	}

	ofstream output;
	vector<uint32_t> events;
	uint32_t event_count = 0;
	uint32_t block_number = 0;
	bool output_swap_needed = false;
	bool closed = false;
};

} // namespace

//-----------
// main
//-----------
int main(int narg, char* argv[])
{
	signal(SIGINT, ctrlCHandle);
	ParseCommandLineArguments(narg, argv);

	if(SPECIFIC_EVENT_TO_KEEP > 0) {
		cout << "Searching for event " << SPECIFIC_EVENT_TO_KEEP << " ..." << endl;
	} else {
		cout << "Skipping " << EVENTS_TO_SKIP << endl;
		cout << "Keeping  " << EVENTS_TO_KEEP << endl;
	}

	unsigned int NEvents = 0;
	unsigned int NEvents_read = 0;
	Process(NEvents, NEvents_read);

	cout << endl;
	cout << " " << NEvents_read << " events read, " << NEvents << " events written" << endl;
	return 0;
}

//-----------
// ParseCommandLineArguments
//-----------
void ParseCommandLineArguments(int narg, char* argv[])
{
	INFILENAMES.clear();

	for(int i = 1; i < narg; i++) {
		char *ptr = argv[i];

		if(ptr[0] == '-') {
			switch(ptr[1]) {
				case 'h': Usage(); break;
				case 'o': OUTFILENAME = &ptr[2]; break;
				case 'b': BUFFER_SIZE = atoi(&ptr[2]); break;
				case 's': EVENTS_TO_SKIP = atoi(&ptr[2]); break;
				case 'k': EVENTS_TO_KEEP = atoi(&ptr[2]); break;
				case 'e': SPECIFIC_OFFSET_TO_KEEP = atoi(&ptr[2]); break;
				case 'E': SPECIFIC_EVENT_TO_KEEP = atoi(&ptr[2]); break;
			}
		} else {
			INFILENAMES.push_back(argv[i]);
		}
	}

	if(INFILENAMES.empty()) {
		cout << endl << "You must enter a filename!" << endl << endl;
		Usage();
	}

	if(SPECIFIC_OFFSET_TO_KEEP > 0) {
		EVENTS_TO_KEEP = 1;
		EVENTS_TO_SKIP = SPECIFIC_OFFSET_TO_KEEP - 1;
	}

	if(SPECIFIC_EVENT_TO_KEEP > 0) {
		EVENTS_TO_KEEP = 1;
		EVENTS_TO_SKIP = 1000000000;
	}

	if(OUTFILENAME.empty()) {
		if(SPECIFIC_OFFSET_TO_KEEP > 0) {
			OUTFILENAME = "evt" + to_string(SPECIFIC_OFFSET_TO_KEEP) + ".evio";
		} else if(SPECIFIC_EVENT_TO_KEEP > 0) {
			OUTFILENAME = "Evt" + to_string(SPECIFIC_EVENT_TO_KEEP) + ".evio";
		} else {
			OUTFILENAME = "culled.evio";
		}
	}
}

//-----------
// Usage
//-----------
void Usage(void)
{
	cout << endl << "Usage:" << endl;
	cout << "     evio_cull_events [-oOutputfile] [-sNeventsToSkip] [-kNeventsToKeep] file1.evio file2.evio ..." << endl;
	cout << endl << "options:" << endl;
	cout << "    -oOutputfile  Set output filename (default: culled.evio)" << endl;
	cout << "    -sNeventsToSkip  Set number of events to skip (default: 0)" << endl;
	cout << "    -kNeventsToKeep  Set number of events to keep (default: 1)" << endl;
	cout << "    -eSingleEvent    Keep one event by file position (count starts at 1)" << endl;
	cout << "    -ESingleEvent    Keep one event by event number" << endl;
	cout << "    -bBufferSize     Initial event buffer size in bytes (default: "
	     << BUFFER_SIZE << ")" << endl;
	cout << endl;
	cout << "Copy a contiguous set of events from the input EVIO files to an output file." << endl;
	cout << "The -e option counts events across all input files; -E matches the event number" << endl;
	cout << "and writes the containing EVIO event if it holds multiple physics events." << endl;
	exit(0);
}

//-----------------------------------------------------------------
// ctrlCHandle
//-----------------------------------------------------------------
void ctrlCHandle(int)
{
	QUIT++;
	cerr << endl << "SIGINT received (" << QUIT << ")....." << endl;
	if(QUIT >= 3) {
		cerr << "3 or more SIGINTs received. exiting..." << endl;
		exit(-1);
	}
}

//-----------
// Process
//-----------
void Process(unsigned int &NEvents, unsigned int &NEvents_read)
{
	NEvents = 0;
	NEvents_read = 0;
	time_t last_time = time(NULL);

	cout << " output file: " << OUTFILENAME << endl;
	EVIOOutputWriter output(OUTFILENAME);
	if(!output.IsOpen()) {
		cerr << "Unable to open output file \"" << OUTFILENAME << "\" for writing" << endl;
		return;
	}

	for(const string &filename : INFILENAMES) {
		cout << "Opening input file : \"" << filename << "\"" << endl;
		HDEVIO input(filename, false);
		if(!input.is_open) {
			cerr << input.err_mess.str() << endl;
			break;
		}

		vector<HDEVIO::EVIOEventRecord*> event_records;
		if(SPECIFIC_EVENT_TO_KEEP > 0) {
			for(HDEVIO::EVIOBlockRecord &block : input.GetEVIOBlockRecords()) {
				for(HDEVIO::EVIOEventRecord &event : block.evio_events) {
					event_records.push_back(&event);
				}
			}
		}

		vector<uint32_t> event_buffer(max<uint32_t>(1, BUFFER_SIZE / sizeof(uint32_t)));
		size_t event_index = 0;
		bool file_error = false;
		while(!QUIT) {
			bool read_event = input.readNoFileBuff(event_buffer.data(),
			                                       static_cast<uint32_t>(event_buffer.size()), false);
			if(!read_event) {
				if(input.err_code == HDEVIO::HDEVIO_USER_BUFFER_TOO_SMALL) {
					event_buffer.resize(input.last_event_len);
					continue;
				}
				if(input.err_code == HDEVIO::HDEVIO_EOF) break;
				cerr << input.err_mess.str() << endl;
				file_error = true;
				break;
			}

			if(SPECIFIC_EVENT_TO_KEEP > 0 && event_index >= event_records.size()) {
				cerr << "DAQ event map ended before event reading completed for \""
				     << filename << "\"" << endl;
				file_error = true;
				break;
			}

			++NEvents_read;

			bool write_event = false;
			if(SPECIFIC_EVENT_TO_KEEP > 0) {
				const HDEVIO::EVIOEventRecord &event = *event_records[event_index++];
				if(event.event_type == HDEVIO::kBT_PHYSICS &&
				   SPECIFIC_EVENT_TO_KEEP >= event.first_event &&
				   SPECIFIC_EVENT_TO_KEEP <= event.last_event) {
					write_event = true;
					if(event.first_event != event.last_event) {
						const uint64_t block_size = event.last_event - event.first_event + 1;
						cout << endl;
						cout << "WARNING: The CODA block size for this data is not \"1\"!" << endl;
						cout << "The entire block of " << block_size << " events is being written" << endl;
						cout << "that contains the requested event." << endl;
						cout << "Events " << event.first_event << " - " << event.last_event
						     << " will be written." << endl;
					}
				}
			} else if(NEvents_read > EVENTS_TO_SKIP) {
				write_event = true;
			}

			if(write_event) {
				const uint32_t event_words = input.last_event_len;
				if(!output.WriteEvent(event_buffer.data(), event_words, input.swap_needed)) {
					cerr << "Error writing output file \"" << OUTFILENAME << "\"" << endl;
					file_error = true;
					break;
				}
				++NEvents;
			}

			if(NEvents >= EVENTS_TO_KEEP) {
				QUIT = true;
				break;
			}

			time_t now = time(NULL);
			if(now - last_time >= 2) {
				cout << "  " << NEvents_read << " events read  " << NEvents
				     << " events written       \r";
				cout.flush();
				last_time = now;
			}
		}
		cout << endl;

		if(file_error || QUIT) break;
	}
	if(!output.Close()) {
		cerr << "Error finalizing output file \"" << OUTFILENAME << "\"" << endl;
	}
}
