#include "Particle.h"
#include "device_pinout.h"
#include "take_measurements.h"
#include "MyPersistentData.h"
#include "Particle_Functions.h"
#include "LoRA_Functions.h"
#include "JsonParserGeneratorRK.h"
#include "GatewayPlatform.h"

char openTimeStr[8] = " ";
char closeTimeStr[8] = " ";


// Prototypes and System Mode calls
SYSTEM_MODE(SEMI_AUTOMATIC);                        // This will enable user code to start executing automatically.
STARTUP(System.enableFeature(FEATURE_RESET_INFO));

#if VERBOSE_SYSTEM_LOGS
SerialLogHandler logHandler(LOG_LEVEL_INFO);     // Full system verbosity for soak diagnostics
#else
SerialLogHandler logHandler(LOG_LEVEL_WARN, {
  { "app", LOG_LEVEL_INFO },
  { "system", LOG_LEVEL_WARN },
  { "comm", LOG_LEVEL_ERROR },
  { "net", LOG_LEVEL_ERROR },
  { "hal", LOG_LEVEL_ERROR },
  { "ncp", LOG_LEVEL_ERROR }
});
#endif

Particle_Functions *Particle_Functions::_instance;

// [static]
Particle_Functions &Particle_Functions::instance() {
    if (!_instance) {
        _instance = new Particle_Functions();
    }
    return *_instance;
}

Particle_Functions::Particle_Functions() {
}

Particle_Functions::~Particle_Functions() {
}

void Particle_Functions::setup() {
  SYSTEM_VERBOSE_LOG("Initializing Particle functions and variables");     // Note: Don't have to be connected but these functions need to in first 30 seconds
    Particle.function("Commands", &Particle_Functions::jsonFunctionParser, this);
}


void Particle_Functions::loop() {
    // Put your code to run during the application thread loop here
}

int Particle_Functions::jsonFunctionParser(String command) {
    // const char * const commandString = "{\"cmd\":[{\"node\":1,\"var\":\"hourly\",\"fn\":\"reset\"},{\"node\":0,\"var\":1,\"fn\":\"lowpowermode\"},{\"node\":2,\"var\":\"daily\",\"fn\":\"report\"}]}";
    // String to put into Uber command window {"cmd":[{"node":1,"var":"hourly","fn":"reset"},{"node":0,"var":1,"fn":"lowpowermode"},{"node":2,"var":"daily","fn":"report"}]}

	int nodeNumber;
	String variable;
	String function;
  char * pEND;
  char messaging[64];
  bool success = true;

	JsonParserStatic<1024, 80> jp;	// Global parser that supports up to 256 bytes of data and 20 tokens

  Log.info("%s", command.c_str());

	jp.clear();
	jp.addString(command);
	if (!jp.parse()) {
		Log.info("Parsing failed - check syntax");
    Particle.publish("cmd", "Parsing failed - check syntax",PRIVATE);
		return 0;
	}

	const JsonParserGeneratorRK::jsmntok_t *cmdArrayContainer;			// Token for the outer array
	jp.getValueTokenByKey(jp.getOuterObject(), "cmd", cmdArrayContainer);
	const JsonParserGeneratorRK::jsmntok_t *cmdObjectContainer;			// Token for the objects in the array (I beleive)

	for (int i=0; i<10; i++) {												// Iterate through the array looking for a match
		cmdObjectContainer = jp.getTokenByIndex(cmdArrayContainer, i);
		if(cmdObjectContainer == NULL) {
      if (i == 0) return 0;                                       // No valid entries
			else break;								                    // Ran out of entries 
		} 
		jp.getValueByKey(cmdObjectContainer, "node", nodeNumber);
		jp.getValueByKey(cmdObjectContainer, "var", variable);
		jp.getValueByKey(cmdObjectContainer, "fn", function);

    // In this section we will parse and execute the commands from the console or JSON - assumes connection to Particle
    // ****************  Note: currently there is no valudiation on the nodeNumbers ***************************
    // Reset Function
		if (function == "reset") {
      // Format - function - reset, node - nodeNumber, variables - either "current", "all" or "nodeData"
      // Test - {"cmd":[{"node":1,"var":"all","fn":"reset"}]}
      if (nodeNumber == 0) {
        if (variable == "nodeData") {
          snprintf(messaging,sizeof(messaging),"Resetting the gateway's node Data");
          nodeDatabase.resetNodeIDs();
          Log.info("Resetting the Gateway node so new database is in effect");
          Particle.publish("Alert","Resetting Gateway",PRIVATE);
          delay(2000);
          System.reset();
        }
        else if (variable == "all") {
            snprintf(messaging,sizeof(messaging),"Resetting the gateway's system and current data");
            sysStatus.initialize();                     // All will reset system values as well
            current.resetEverything();
            nodeDatabase.initialize();
        }
        else snprintf(messaging,sizeof(messaging),"Resetting the gateway's current data");
        current.resetEverything();
      } 
      else {
        if (variable == "all") {
          snprintf(messaging,sizeof(messaging),"Resetting node %d's system and current data", nodeNumber);
          LoRA_Functions::instance().changeAlert(nodeNumber,5);    // Alertcode 5 will reset all data on the node
        }
        else {
          snprintf(messaging,sizeof(messaging),"Resetting node %d's current data", nodeNumber);
          LoRA_Functions::instance().changeAlert(nodeNumber,6);                    // Alertcode 6 will only reset all the current data on the node
        }
      }
    }
    // Reporting Frequency Function
    else if (function == "freq") {   
      // Format - function - freq, node - 0, variables - 2-60 (must be divisiable by two)
      // Test - {"cmd":[{"node":0,"var":"5","fn":"freq"}]}
      int tempValue = strtol(variable,&pEND,10);                       // Looks for the first integer and interprets it
      if ((tempValue > 0) && (tempValue <= 480) && (tempValue % 60 == 0)) {
        snprintf(messaging,sizeof(messaging),"Setting reporting frequency to %d minutes", tempValue);
        sysStatus.set_updatedFrequencyMinutes(tempValue);
      }
      else {
        snprintf(messaging,sizeof(messaging),"Not a valid reporting frequency");
        success = false;                                                       // Make sure it falls in a valid range or send a "fail" result
      }
    }
    // Stay Connected
    else if (function == "stay") {
      // Format - function - rpt, node - 0, variables - true or false
      // Test - {"cmd":[{"node":0,"var":"true" or "false","fn":"stay"}]}
      if (variable == "true") {
        snprintf(messaging,sizeof(messaging),"Going to keep Gateway on Particle and LoRA networks");
        sysStatus.set_connectivityMode(1);
      }
      else {
        snprintf(messaging,sizeof(messaging),"Going back to normal connectivity");
        sysStatus.set_connectivityMode(0);                            // Make sure we are set to not connect on resetart.
        sysStatus.flush(true);    
        Particle_Functions::disconnectFromParticle();                 // Can't reset if modem is powered up
        System.reset();                                               // Needed to disconnect from LoRA
      }
    }
    // Node ID Report
    else if (function == "rpt") {
      // Format - function - rpt, node - 0, variables - NA
      // Test - {"cmd":[{"node":0,"var":" ","fn":"rpt"}]}
      snprintf(messaging,sizeof(messaging),"Printing nodeID Data");
      LoRA_Functions::instance().printNodeData(true);
    }
    // Setting Open and close hours
    else if (function == "open") {
      // Format - function - open, node - 0, variables - 0-12 open hour
      // Test - {"cmd":[{"node":0, "var":"6","fn":"open"}]}
      int tempValue = strtol(variable,&pEND,10);                       // Looks for the first integer and interprets it
      if ((tempValue >= 0) && (tempValue <= 12)) {
        snprintf(messaging,sizeof(messaging),"Setting opening hour to %d:00", tempValue);
        sysStatus.set_openTime(tempValue);
      }
      else {
        snprintf(messaging,sizeof(messaging),"Open hour - must be 0-12");
        success = false;                                                       // Make sure it falls in a valid range or send a "fail" result
      }
    }
    else if (function == "close") {
      // Format - function - close, node - 0, variables - 13-24 open hour
      // Test - {"cmd":[{"node":0, "var":"21","fn":"close"}]}
      int tempValue = strtol(variable,&pEND,10);                       // Looks for the first integer and interprets it
      if ((tempValue >= 13 ) && (tempValue <= 24)) {
        snprintf(messaging,sizeof(messaging),"Setting closing hour to %d:00", tempValue);
        sysStatus.set_closeTime(tempValue);
      }
      else {
        snprintf(messaging,sizeof(messaging),"Close hour - must be 13-24");
        success = false;                                                       // Make sure it falls in a valid range or send a "fail" result
      }
    }
    // Setting the sensor type
    else if (function == "type") {
      // Format - function - type, node - nodeNumber, variables - 0 (car), 1(person), 2(TBD) 
      // Test - {"cmd":[{"node":1, "var":"1","fn":"type"}]}
      int tempValue = strtol(variable,&pEND,10);                       // Looks for the first integer and interprets it
      if ((tempValue >= 0 ) && (tempValue <= 2)) {
        snprintf(messaging,sizeof(messaging),"Setting sensor type to %d for node %d", tempValue, nodeNumber);
        if (!LoRA_Functions::instance().changeType(nodeNumber,tempValue)) success = false;  // Make a new entry in the nodeID database
        else LoRA_Functions::instance().changeAlert(nodeNumber,7);         // Forces the node to update its sensor Type (on Join, node sets the Gateway)
      }
      else {
        snprintf(messaging,sizeof(messaging),"Sensor Type  - must be 0-2");
        success = false;                                                       // Make sure it falls in a valid range or send a "fail" result
      }
    }
    // Simulated NodeDB entry management for testing
    else if (function == "sim") {
      // Format - function - sim, node - N (1-10), var - 1 (create) or 0 (clear)
      // Test - {"cmd":[{"node":1, "var":"1","fn":"sim"}]} or {"cmd":[{"node":1, "var":"0","fn":"sim"}]}
      // Note: unlike other functions, 'node' here targets a specific NodeDB slot, not the gateway (node 0)
      int nodeNum = nodeNumber;
      int createFlag = strtol(variable,&pEND,10);

      if ((nodeNum < 1) || (nodeNum > 10)) {
        snprintf(messaging,sizeof(messaging),"Simulated node - node must be 1-10");
        success = false;
      }
      else if ((createFlag < 0) || (createFlag > 1)) {
        snprintf(messaging,sizeof(messaging),"Simulated node - var must be 0 (clear) or 1 (create)");
        success = false;
      }
      else {
        // Load the actual NodeDB JSON into its own parser. The outer `jp`
        // above holds the incoming command JSON ({"cmd":[...]}), which has
        // no "nodes" key - reusing it here always fails the lookup below.
        const String nodeDbJson = nodeDatabase.get_nodeIDJson();
        JsonParserStatic<nodeIDData::NODEDB_JSON_BYTES, nodeIDData::NODEDB_JSON_TOKENS> nodeDbParser;
        nodeDbParser.clear();
        nodeDbParser.addString(nodeDbJson);

        const JsonParserGeneratorRK::jsmntok_t *nodesArrayContainer;
        if (!nodeDbParser.parse() || !nodeDbParser.getValueTokenByKey(nodeDbParser.getOuterObject(), "nodes", nodesArrayContainer) || !nodesArrayContainer) {
          snprintf(messaging,sizeof(messaging),"NodeDB not available");
          success = false;
        }
        else {
          // Find the entry by its "node" value, not by array position - a previous
          // clear compacts the array, so position and node number need not agree.
          const JsonParserGeneratorRK::jsmntok_t *nodeObjectContainer = NULL;
          for (int i = 0; i < (int)nodesArrayContainer->size; i++) {
            const JsonParserGeneratorRK::jsmntok_t *candidate = nodeDbParser.getTokenByIndex(nodesArrayContainer, i);
            if (candidate == NULL) break;
            int storedNodeNumber = 0;
            nodeDbParser.getValueByKey(candidate, "node", storedNodeNumber);
            if (storedNodeNumber == nodeNum) {
              nodeObjectContainer = candidate;
              break;
            }
          }

          if (createFlag == 1) {
            // Create a simulated entry
            if (nodeObjectContainer != NULL) {
              // Slot is occupied - check if it's already simulated
              String dID;
              nodeDbParser.getValueByKey(nodeObjectContainer, "dID", dID);
              if (dID.startsWith("5177")) {
                snprintf(messaging,sizeof(messaging),"Simulated node %d already exists", nodeNum);
              }
              else {
                // Real node occupies this slot - reject
                snprintf(messaging,sizeof(messaging),"Cannot create simulated node %d - slot occupied by real node", nodeNum);
                success = false;
              }
            }
            else {
              // Slot is free - create simulated entry
              // Generate fake deviceID: "5177" + zero-padded node number + filler hex
              char fakeDeviceID[25];
              snprintf(fakeDeviceID, sizeof(fakeDeviceID), "51770%d00000000000000%d", nodeNum, nodeNum);
              int fakeRadioID = 12345 + nodeNum;  // Deterministic fake radioID

              JsonModifier mod(nodeDbParser);
              mod.startAppend(nodeDbParser.getOuterArray());
              mod.startObject();
              mod.insertKeyValue("node", nodeNum);
              mod.insertKeyValue("dID", fakeDeviceID);
              mod.insertKeyValue("rID", fakeRadioID);
              mod.insertKeyValue("last", Time.now());
              mod.insertKeyValue("type", 3);
              mod.insertKeyValue("succ", 0.75f);
              mod.insertKeyValue("pend", 0);
              mod.insertKeyValue("desiredReportFrequency", 60);
              mod.insertKeyValue("nodeAcknowledgedFrequency", 60);
              mod.finishObjectOrArray();
              mod.finish();

              if (!nodeDatabase.saveNodeIDJson(nodeDbParser.getBuffer(), nodeDbParser.getOffset(), true)) {
                snprintf(messaging,sizeof(messaging),"Failed to save simulated node %d", nodeNum);
                success = false;
              }
              else if (!LoRA_Functions::instance().refreshNodeDatabaseCache()) {
                // FRAM write succeeded but the real join/report path's cache
                // failed to reload - the sim entry would be invisible to
                // real traffic, so treat this as a failure.
                snprintf(messaging,sizeof(messaging),"Simulated node %d saved but cache refresh failed", nodeNum);
                success = false;
              }
              else {
                snprintf(messaging,sizeof(messaging),"Simulated node %d created", nodeNum);
              }
            }
          }
          else {
            // Clear a simulated entry
            if (nodeObjectContainer == NULL) {
              snprintf(messaging,sizeof(messaging),"Node %d slot is empty", nodeNum);
            }
            else {
              String dID;
              nodeDbParser.getValueByKey(nodeObjectContainer, "dID", dID);
              if (!dID.startsWith("5177")) {
                snprintf(messaging,sizeof(messaging),"Cannot clear node %d - slot occupied by real node", nodeNum);
                success = false;
              }
              else {
                // Rebuild the JSON manually by iterating through and skipping the target
                String newJson = "{\"nodes\":[";
                bool firstNode = true;

                for (int i = 0; i < (int)nodesArrayContainer->size; i++) {
                  const JsonParserGeneratorRK::jsmntok_t *oldNode = nodeDbParser.getTokenByIndex(nodesArrayContainer, i);
                  if (oldNode != NULL) {
                    int oldNodeNum;
                    nodeDbParser.getValueByKey(oldNode, "node", oldNodeNum);
                    if (oldNodeNum != nodeNum) {
                      if (!firstNode) newJson += ",";

                      // Extract all fields from the existing node
                      String oldDID, oldType;
                      int oldRadioID, oldLast, oldPend, oldDRF, oldNAF;
                      float oldSucc;

                      nodeDbParser.getValueByKey(oldNode, "dID", oldDID);
                      nodeDbParser.getValueByKey(oldNode, "rID", oldRadioID);
                      nodeDbParser.getValueByKey(oldNode, "last", oldLast);
                      nodeDbParser.getValueByKey(oldNode, "type", oldType);
                      nodeDbParser.getValueByKey(oldNode, "succ", oldSucc);
                      nodeDbParser.getValueByKey(oldNode, "pend", oldPend);
                      nodeDbParser.getValueByKey(oldNode, "desiredReportFrequency", oldDRF);
                      nodeDbParser.getValueByKey(oldNode, "nodeAcknowledgedFrequency", oldNAF);

                      // Build JSON object string
                      newJson += "{\"node\":" + String(oldNodeNum);
                      newJson += ",\"dID\":\"" + oldDID + "\"";
                      newJson += ",\"rID\":" + String(oldRadioID);
                      newJson += ",\"last\":" + String(oldLast);
                      newJson += ",\"type\":" + oldType;
                      newJson += String::format(",\"succ\":%.2f", oldSucc);
                      newJson += ",\"pend\":" + String(oldPend);
                      newJson += ",\"desiredReportFrequency\":" + String(oldDRF);
                      newJson += ",\"nodeAcknowledgedFrequency\":" + String(oldNAF);
                      newJson += "}";
                      firstNode = false;
                    }
                  }
                }
                newJson += "]}";

                if (!nodeDatabase.saveNodeIDJson(newJson.c_str(), newJson.length(), true)) {
                  snprintf(messaging,sizeof(messaging),"Failed to clear simulated node %d", nodeNum);
                  success = false;
                }
                else if (!LoRA_Functions::instance().refreshNodeDatabaseCache()) {
                  snprintf(messaging,sizeof(messaging),"Simulated node %d cleared but cache refresh failed", nodeNum);
                  success = false;
                }
                else {
                  snprintf(messaging,sizeof(messaging),"Simulated node %d cleared", nodeNum);
                }
              }
            }
          }
        }
      }
    }
    // Power Cycle the Device
    else if (function == "pwr") {
      // Format - function - pwr, node - 0, variables - 1
      // Test - {"cmd":[{"node":0, "var":"1","fn":"pwr"}]}
      int tempValue = strtol(variable,&pEND,10);                       // Looks for the first integer and interprets it
      if (tempValue == 1) {
        snprintf(messaging,sizeof(messaging),"Setting Alert Code to Trigger Reset");
        sysStatus.set_alertCodeGateway(1);
        sysStatus.set_alertTimestampGateway(Time.now());
      }
      else {
        snprintf(messaging,sizeof(messaging),"Power Cycle value not = 1)");
        success = false;                                                       // Make sure it falls in a valid range or send a "fail" result
      }
    }
    // Cloud Availability Window Duration
    else if (function == "avail") {
      // Format - function - avail, node - 0, variables - 1-5 (minutes)
      // Test - {"cmd":[{"node":0, "var":"3","fn":"avail"}]}
      int tempValue = strtol(variable,&pEND,10);                       // Looks for the first integer and interprets it
      if ((tempValue >= 1) && (tempValue <= 5)) {
        snprintf(messaging,sizeof(messaging),"Setting availability window to %d minutes", tempValue);
        sysStatus.set_availabilityMinutes(tempValue);
      }
      else {
        snprintf(messaging,sizeof(messaging),"Availability window - must be 1-5 minutes");
        success = false;                                                       // Make sure it falls in a valid range or send a "fail" result
      }
    }
    // What if none of these functions are recognized
    else {
      snprintf(messaging,sizeof(messaging),"Not a valid command");
      success = false;
    }

    Log.info("%s", messaging);
    if (Particle.connected()) Particle.publish("cmd",messaging,PRIVATE);
	}
	return success;
}

bool Particle_Functions::disconnectFromParticle()                      // Ensures we disconnect cleanly from Particle
                                                                       // Updated based on this thread: https://community.particle.io/t/waitfor-particle-connected-timeout-does-not-time-out/59181
{
  return disconnectNetworkForSleep();
}