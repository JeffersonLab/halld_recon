#include "DTrigger_factory.h"
#include <bitset>
#include "BCAL/DBCALHit.h"
#include "FCAL/DFCALHit.h"

#include <JANA/JEvent.h>
#include "DANA/DEvent.h"


//------------------
// Init
//------------------
void DTrigger_factory::Init()
{
	auto app = GetApplication();

	EMULATE_FCAL_LED_TRIGGER = true;
	EMULATE_BCAL_LED_TRIGGER = true;

    EMULATE_CAL_ENERGY_SUMS = true;
	
	FCAL_LED_NHITS_THRESHOLD = 250;  // same as FCAL:MAX_HITS_FOR_CLUSTERING: above it no FCAL clusters are made

	string locUsageString = "Set the BCAL LED front panel trigger bit (0x100 upstream, 0x200 downstream) for LED pulses that leak into other triggers (1/0, on by default; see DBCALLEDTag.h)";
	app->SetDefaultParameter("TRIGGER:EMULATE_BCAL_LED_TRIGGER", EMULATE_BCAL_LED_TRIGGER, locUsageString);
	app->SetDefaultParameter("TRIGGER:BCAL_LED_EMIN", dBCALLEDParameters.EMIN,
		"BCAL LED tag: minimum raw DBCALHit energy summed over both ends (GeV)");
	app->SetDefaultParameter("TRIGGER:BCAL_LED_DT_END", dBCALLEDParameters.DT_END,
		"BCAL LED tag: |t_US - t_DS| (ns) above which a cell counts as lit from one end");
	app->SetDefaultParameter("TRIGGER:BCAL_LED_NEND", dBCALLEDParameters.NEND,
		"BCAL LED tag: minimum number of cells lit from the pulsed end");
	app->SetDefaultParameter("TRIGGER:BCAL_LED_END_RATIO", dBCALLEDParameters.END_RATIO,
		"BCAL LED tag: cells lit from the pulsed end must outnumber the other end by this factor");
	app->SetDefaultParameter("TRIGGER:FCAL_LED_NHITS_THRESHOLD", FCAL_LED_NHITS_THRESHOLD,
		"FCAL LED emulation: set 0x004 if there are more than this many DFCALHits");
	locUsageString = "Set the FCAL LED front panel trigger bit (0x004) for FCAL LED pulses read out again by a physics trigger (1/0, on by default)";
	app->SetDefaultParameter("TRIGGER:EMULATE_FCAL_LED_TRIGGER", EMULATE_FCAL_LED_TRIGGER, locUsageString);
	locUsageString = "Calculate calorimter energy sums using emulated triggers (1/0, off by default)";
	app->SetDefaultParameter("TRIGGER:EMULATE_CAL_ENERGY_SUMS", EMULATE_CAL_ENERGY_SUMS, locUsageString);

	locUsageString = "";
	app->SetDefaultParameter("TRIGGER:MC_TRIGGER_TAG", MC_TRIGGER_TAG, locUsageString);
	locUsageString = "";
	app->SetDefaultParameter("TRIGGER:DATA_SIM_TRIGGER_TAG", DATA_SIM_TRIGGER_TAG, locUsageString);

}


//------------------
// BeginRun
//------------------
void DTrigger_factory::BeginRun(const std::shared_ptr<const JEvent>& event)
{
	map<string,string> trigger_tags;
	if( DEvent::GetCalib(event, "/ANALYSIS/dtrigger_types", trigger_tags) ) {
		jerr << "Cannot find requested /ANALYSIS/dtrigger_types in CCDB for this run!" << endl;
		return; // RESOURCE_UNAVAILABLE;
	}
	
	if (trigger_tags.find("data_tag") != trigger_tags.end()) {
		DATA_SIM_TRIGGER_TAG = trigger_tags["data_tag"];
	} else {
		jerr << "Unable to get DATA_SIM_TRIGGER_TAG from /ANALYSIS/dtrigger_types !" << endl;
		return; // RESOURCE_UNAVAILABLE;
	}
	if (trigger_tags.find("mc_tag") != trigger_tags.end()) {
		MC_TRIGGER_TAG = trigger_tags["mc_tag"];
	} else {
		jerr << "Unable to get MC_TRIGGER_TAG from /ANALYSIS/dtrigger_types !" << endl;
		return; // RESOURCE_UNAVAILABLE;
	}

	// we can't save empty strings in CCDB, or at least if we do they won't be read back properly
	// so we need to have some placeholder string stored in CCDB
	if( DATA_SIM_TRIGGER_TAG == "NULL" )
		DATA_SIM_TRIGGER_TAG = "";
	if( MC_TRIGGER_TAG == "NULL" )
		MC_TRIGGER_TAG = "";
	
}


//------------------
// Process
//------------------
void DTrigger_factory::Process(const std::shared_ptr<const JEvent>& event)
{
	vector<const DL1Trigger*> locL1Triggers;
	event->Get(locL1Triggers);
	const DL1Trigger* locL1Trigger = locL1Triggers.empty() ? NULL : locL1Triggers[0];

	DTrigger *locTrigger = new DTrigger;
	
	//SET LEVEL-1 TRIGGER INFO
	if(locL1Trigger != NULL)
	{
	        locTrigger->Set_L1TriggerBits(locL1Trigger->trig_mask);
		uint32_t locFpTrigMask = locL1Trigger->fp_trig_mask;
	
		// Sometimes the BCAL/FCAL LED trigger also trip the main physics trigger,
		// due to hardware problems, afterglow, etc...
		// These events are generally easy to identify due to their extremely large
		// occupancies in the calorimeters.  So, we allow the option to exclude
		// these events by setting the trigger bits when it looks like they are firing
		
		uint32_t locEmulatedBits = 0;
		const uint32_t locBCALLEDBits = DBCALLEDTag::kUpstreamLEDBit | DBCALLEDTag::kDownstreamLEDBit;
		if(EMULATE_BCAL_LED_TRIGGER && (locFpTrigMask & locBCALLEDBits) == 0) {
		    vector<const DBCALHit *> bcal_hits;
			event->Get(bcal_hits);
			// unphysical BCAL energy with the light coming from one end: 0x100 (upstream) or 0x200 (downstream)
			locEmulatedBits |= DBCALLEDTag::FromHits(bcal_hits, dBCALLEDParameters);
		}
		
		if(EMULATE_FCAL_LED_TRIGGER && (locFpTrigMask & 0x004) == 0) {
		    vector<const DFCALHit *> fcal_hits;
			event->Get(fcal_hits);
			
			if( fcal_hits.size() > FCAL_LED_NHITS_THRESHOLD) {
				locEmulatedBits |= 0x004;
			}
		}
		
		locTrigger->Set_L1FrontPanelTriggerBits(locFpTrigMask | locEmulatedBits);
		locTrigger->Set_EmulatedFrontPanelTriggerBits(locEmulatedBits);

        // use realistic trigger simulation to calculate what the BCAL & FCAL energies
        // used in the trigger decision were - hopefully this is good enough
        // eventually we'll get the values directly from the firmware
        if(EMULATE_CAL_ENERGY_SUMS) {
            vector<const DL1MCTrigger*> locMCTriggers;
            event->Get(locMCTriggers, DATA_SIM_TRIGGER_TAG);
            const DL1MCTrigger* locMCTrigger = locMCTriggers.empty() ? NULL : locMCTriggers[0];

            if(locMCTrigger != NULL)
            {
                locTrigger->Set_GTP_BCALEnergy(locMCTrigger->bcal_gtp_en);
                locTrigger->Set_GTP_FCALEnergy(locMCTrigger->fcal_gtp_en);
				locTrigger->Set_GTP_ECALEnergy(locMCTrigger->ecal_gtp_en);
				locTrigger->Set_GTP_FCAL2Energy(locMCTrigger->fcal2_gtp_en);
            }
        }

	}
	else 
    {
        // IF TRIGGER INFO IS NOT IN THE DATA STREAM, LOAD TRIGGER SIMULATIONS LAZILY
        
        locTrigger->Set_L1TriggerBits(0);
        locTrigger->Set_L1FrontPanelTriggerBits(0); 

        // cerr << " event status = " << std::bitset<32>(locEventLoop->GetJEvent().GetStatus()) << endl;

        // don't bother simulating the trigger for non-physics events
        // for now, just don't run this for EVIO (raw data) events
        auto status_bits = event->GetSingle<DStatusBits>();
        if( status_bits->GetStatusBit(kSTATUS_EVIO) ){
            Insert(locTrigger);
            return;
        }

        // realistic trigger simulation
        vector<const DL1MCTrigger*> locMCTriggers;
        event->Get(locMCTriggers, MC_TRIGGER_TAG);
        const DL1MCTrigger* locMCTrigger = locMCTriggers.empty() ? NULL : locMCTriggers[0];
	
        if(locMCTrigger != NULL)
        {        
            //IS MC DATA: USE SIMULATED TRIGGER INFORMATION IF AVAILABLE
            locTrigger->Set_L1TriggerBits(locMCTrigger->trig_mask);
            locTrigger->Set_L1FrontPanelTriggerBits(0);
            locTrigger->Set_GTP_BCALEnergy(locMCTrigger->bcal_gtp_en);
            locTrigger->Set_GTP_FCALEnergy(locMCTrigger->fcal_gtp_en);
			locTrigger->Set_GTP_ECALEnergy(locMCTrigger->ecal_gtp_en);
			locTrigger->Set_GTP_FCAL2Energy(locMCTrigger->fcal2_gtp_en);
        }
    }

	//SET LEVEL-3 TRIGGER INFO HERE

	Insert(locTrigger);
}
