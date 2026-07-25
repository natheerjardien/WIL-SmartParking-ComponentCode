#include <Arduino.h> // includes the core framework needed to run arduino commands on the esp32
#include <WiFi.h> // brings in the library needed to connect the esp32 to the local network
#include <Firebase_ESP_Client.h> // pulls in the main mobizt library to communicate with google servers

// helper files included with the firebase esp client library
#include "addons/TokenHelper.h" // helps manage and refresh the secure auth tokens for firebase
#include "addons/RTDBHelper.h" // provides extra functions to make realtime database updates easier

// parameters configured
#define WIFI_SSID "HUAWEI-B525-B6DF" // sets the exact name of our wifi network so the board can find it
#define WIFI_PASSWORD "0L659M2Y403" // sets the password needed to authenticate with router

#define API_KEY "AIzaSyDbL55frdOhcMZPmW3HiUFhBb7AWbj6Nwg" // defines the secure web api key google needs to authorize the device
#define DATABASE_URL "https://wil-smartparking-default-rtdb.firebaseio.com" // points the code to our specific database url (firebase)

// pin assignments
const int TRIG_PIN = 5; // assigns gpio 5 to send the ultrasonic sound pulse
const int ECHO_PIN = 18; // assigns gpio 18 to listen for the bouncing sound wave
const int BLUE_LED_PIN = 21; // assigns gpio 21 to control the blue led for occupied bays
const int YELLOW_LED_PIN = 22; // assigns gpio 22 to control the yellow led for open bays
const int SOFTWARE_GND = 19; // assigns gpio 19 as a fake ground pin to fix hardware wiring issues

// thresholds & timers
const int OCCUPIED_THRESHOLD_CM = 40; // defines how close a car needs to be in centimeters to count as parked
const unsigned long SENSOR_INTERVAL_MS = 50; // sets a 50 millisecond delay between sensor pings to prevent echo overlaps

// state tracking
bool currentOccupiedState = false; // stores whether the bay is currently full or empty
int consecutiveMatches = 0; // keeps track of how many times in a row the sensor saw the same state
const int DEBOUNCE_COUNT = 3; // sets the rule that we need 3 identical readings to confirm a real car and ignore glitches

unsigned long lastSensorReadTime = 0; // stores the timestamp of the last ping so we can track the 50ms intervals
unsigned long lastDistancePushTime = 0; // stores the timestamp of the last firebase distance update to avoid spamming the cloud
int lastDistanceCm = 0; // keeps track of the previous distance reading to check if the car moved

// firebase objects
FirebaseData fbdo; // creates the main data object that holds network payloads and responses
FirebaseAuth auth; // creates the auth object that handles your anonymous sign-in session
FirebaseConfig config; // creates the config object that stores your api key and url

// declaring our fucntions
int readDistanceCM(); // tells the compiler this custom sensor math function exists later in the file
void updateLEDs(bool occupied); // tells the compiler this custom led switching function exists later in the file

// our setup
void setup() 
{ // runs exactly once when the board turns on
  Serial.begin(115200); // opens a serial connection at 115200 baud rate so we can print messages to the computer

  // pin modes
  pinMode(TRIG_PIN, OUTPUT); // configures the trigger pin to send electricity out
  pinMode(ECHO_PIN, INPUT); // configures the echo pin to read electricity coming in
  pinMode(BLUE_LED_PIN, OUTPUT); // sets the blue led pin to output mode so it can shine
  pinMode(YELLOW_LED_PIN, OUTPUT); // sets the yellow led pin to output mode so it can shine

  // software ground activation
  pinMode(SOFTWARE_GND, OUTPUT); // configures gpio 19 to act as an output pin
  digitalWrite(SOFTWARE_GND, LOW); // forces gpio 19 to 0 volts so it acts as a fake ground connection

  // initial led state 
  digitalWrite(BLUE_LED_PIN, LOW); // turns off the blue led so we start with a clean slate
  digitalWrite(YELLOW_LED_PIN, LOW); // turns off the yellow led so we start with a clean slate

  // wifi initialization
  WiFi.mode(WIFI_STA); // sets the esp32 as a wifi station so it acts like a normal device
  WiFi.setSleep(false); // disables wifi sleep mode to prevent the connection from dropping during the heavy handshake
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD); // tells the board to actually connect to the router using the credentials defined above
  
  Serial.print("Connecting to Wi-Fi"); // prints a message to the monitor so we know its working

  while (WiFi.status() != WL_CONNECTED) 
  { // loops continuously as long as the wifi is not connected yet
    delay(500); // waits half a second before checking the wifi status again
    Serial.print("."); // prints a dot to the screen to show that its still trying
  } // ends the while loop once the wifi successfully connects

  Serial.println("\nWi-Fi connection verified and active!"); // drops to a new line and confirms the connection worked

  // firebase credentials configuration
  config.api_key = API_KEY; // loads our google web api key into the firebase configuration
  config.database_url = DATABASE_URL; // loads our realtime database link into the firebase configuration

  // anonymous authentication (bypass)
  if (Firebase.signUp(&config, &auth, "", "")) 
  { // attempts to authenticate with google using an anonymous user account
    Serial.println("Firebase Auth Successful"); // prints a success message if the anonymous sign in worked
  } 
  else 
  { // runs this fallback if google rejects the authentication attempt
    Serial.printf("Firebase Signup Error: %s\n", config.signer.signupError.message.c_str()); // prints the exact error message from google to help us debug
  }

  // assign token callback
  config.token_status_callback = tokenStatusCallback; // tells the library to run the tokenhelper script in the background to keep the session alive

  // initialize firebase
  Firebase.begin(&config, &auth); // officially starts the firebase background tasks using all our settings
  Firebase.reconnectWiFi(true); // tells the library to automatically reconnect if the wifi drops out
}

// main looping section
void loop() 
{ // runs thousands of times a second forever
  unsigned long currentMillis = millis(); // grabs the current board runtime in milliseconds for our non-blocking timers
  
  // non-blocking 50ms read cycle
  if (currentMillis - lastSensorReadTime >= SENSOR_INTERVAL_MS) 
  { // checks if 50 milliseconds have passed since the last time we pinged the sensor
    lastSensorReadTime = currentMillis; // resets the timer so we can start counting the next 50 milliseconds

    int distanceCm = readDistanceCM(); // calls our custom math function and stores the physical distance as an integer
    
    if (distanceCm > 0) 
    { // makes sure we dont print broken readings or hardware timeout errors
      Serial.printf("live distance: %d cm\n", distanceCm); // prints the live distance constantly to the serial monitor for accuracy
    }

    // updates firebase distance even if state hasnt chnaged
    if (distanceCm > 0 && distanceCm != lastDistanceCm && currentMillis - lastDistancePushTime >= 1500) 
    { // checks if the distance changed and makes sure we wait at least 1.5 seconds between uploads so we dont spam the cloud
      lastDistanceCm = distanceCm; // saves the new distance so we can compare it again next time
      lastDistancePushTime = currentMillis; // resets the upload timer so we dont push again too soon
      
      if (Firebase.ready()) 
      { // double checks that the cloud connection is fully awake and ready for data
        Firebase.RTDB.setInt(&fbdo, "/parking/bay_01/distanceCm", distanceCm); // uploads the exact live distance to our google database
      }
    }
    
    // evaluates the instant raw state
    bool rawOccupiedState = (distanceCm > 0 && distanceCm < OCCUPIED_THRESHOLD_CM); // figures out if a car is there by checking if the distance is valid and under 40cm

    // debouncing logic (prevent false triggers from noise)
    if (rawOccupiedState != currentOccupiedState) 
    { // checks if the new sensor reading is completely different from the currently saved parking bay status
      consecutiveMatches++; // adds one to our confirmation counter since we saw a change
      if (consecutiveMatches >= DEBOUNCE_COUNT) 
      { // checks if we saw the exact same change 3 times in a row to confirm it isnt a glitch
        currentOccupiedState = rawOccupiedState; // officially changes the bay status in the brain of the esp32
        consecutiveMatches = 0; // resets the confirmation counter back to zero for the next event
        
        // update leds instantly
        updateLEDs(currentOccupiedState); // calls our custom led function to swap the physical lights instantly
        
        // pushes state to firebase realtime database
        if (Firebase.ready()) 
        { // checks if the google connection is stable enough to receive our state change
          Firebase.RTDB.setBool(&fbdo, "/parking/bay_01/isOccupied", currentOccupiedState); // pushes a true or false flag to the cloud based on if the bay is full
          Firebase.RTDB.setInt(&fbdo, "/parking/bay_01/distanceCm", distanceCm); // pushes the exact final distance that triggered the flip just in case
          Firebase.RTDB.setDouble(&fbdo, "/parking/bay_01/lastUpdate", (double)millis()); // pushes a timestamp so our app knows exactly when the car parked
          
          Serial.print("Firebase Updated. Occupied: "); // prints a label to the serial monitor so we know the cloud got hit
          Serial.println(currentOccupiedState ? "YES" : "NO"); // prints a clean yes or no depending on the new state
        }
      }
    } 
    else 
    { // runs this code if the sensor reading matches what we already knew
      consecutiveMatches = 0; // resets the counter because nothing new or interesting happened
    }
  }
}

// hardware helper functions
int readDistanceCM() 
{ // custom function that does the physical sound wave math
  digitalWrite(TRIG_PIN, LOW); // makes sure the trigger pin is completely quiet before we start
  delayMicroseconds(2); // waits a tiny 2 microseconds to let the voltage settle
  digitalWrite(TRIG_PIN, HIGH); // blasts a high voltage to the trigger pin to fire the sound wave
  delayMicroseconds(10); // keeps the blast going for exactly 10 microseconds as required by the sensor hardware
  digitalWrite(TRIG_PIN, LOW); // kills the voltage to stop the blast and wait for the echo

  long duration = pulseIn(ECHO_PIN, HIGH, 25000); // listens on the echo pin and counts how many microseconds it takes for the bounce to return

  if (duration == 0) 
  { // checks if the pulsein function timed out and gave us a zero
    return -1; // returns a negative one as an error code so the main loop knows it was a blind spot or misfire
  }

  return duration * 0.034 / 2; // multiplies the flight time by the speed of sound and halves it to get the final centimeter distance (yea heavy math lmaoo)
}

void updateLEDs(bool occupied) 
{ // starts the custom function that handles turning the specific leds on or off based on the bays status
  if (occupied) 
  { // checks if the boolean flag passed into the function says a car is there
    digitalWrite(BLUE_LED_PIN, HIGH);  // turns the blue led on to show the spot is taken
    digitalWrite(YELLOW_LED_PIN, LOW); // turns the yellow led off to remove the available indicator
  } 
  else 
  { // runs this if the boolean flag says the bay is completely empty
    digitalWrite(BLUE_LED_PIN, LOW); // turns the blue led off since the car left
    digitalWrite(YELLOW_LED_PIN, HIGH);  // turns the yellow led on to show drivers it is open
  }
}

/*
References:

Mobizt, 2026. Firebase-ESP-Client. [online] Available at: <https://github.com/mobizt/Firebase-ESP-Client> [Accessed 21 July 2026].
- what was used: the #include <Firebase_ESP_Client.h> library, local token generation, and the Firebase.RTDB logic
- how it was useful: this allowed the board to bypass googles cloud security rules and push live parking state data directly to the 
  realtime database without us needing to build or host a custom api

Espressif Systems, 2026. arduino-esp32. [online] Available at: <https://github.com/espressif/arduino-esp32> [Accessed 16 July 2026].
- what was used: the #include <WiFi.h> and #include <Arduino.h> frameworks, plus core hardware functions like pinMode() and digitalWrite()
- how it was useful: this is the official manufacturer framework that actually gave the esp32 the ability to connect to the local network 
  and tweak the physical gpio pins to switch the leds and create the software ground

Arduino, 2026. ArduinoCore-API. [online] Available at: <https://github.com/arduino/ArduinoCore-API> [Accessed 16 July 2026].
- what was used: the pulseIn(), delayMicroseconds() and millis() functions
- how it was useful: instead of relying on a pre built sensor library, this core api gave us the microsecond timing needed to 
  calculate the aj-sr04m soundwave flight time and the non-blocking timer logic to prevent the main loop from freezing

PlatformIO, 2026. platformio-core. [online] Available at: <https://github.com/platformio/platformio-core> [Accessed 17 July 2026].
- what was used: the build environment and platformio.ini configuration architecture (similar to Arduino allowing us to flash the esp32)
- how it was useful: standard arduino ide struggles with massive libraries, so this core system was used to successfully compile the heavy 
  firebase and wifi c++ libraries and flash them to the limited memory of the esp32

*/