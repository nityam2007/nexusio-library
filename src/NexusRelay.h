/**
 * NexusRelay.h - Modular Relay Output Handler
 * 
 * Super easy relay control - just configure and go!
 * No manual pin control, state tracking, or timing needed.
 * 
 * Supports:
 * - Simple ON/OFF relays (lights, fans, motors)
 * - Timed relays (auto-off after X seconds)
 * - Pulse relays (brief ON pulse for gates/doors)
 * - Interlocked relays (only one ON at a time)
 * - Fade support (for dimmers with PWM)
 * 
 * Version: 1.4.0
 */

#ifndef NEXUS_RELAY_H
#define NEXUS_RELAY_H

#include <Arduino.h>
#include <functional>

// ============================================================================
// RELAY TYPE ALIASES - Makes code readable!
// ============================================================================

/**
 * Relay Type - What kind of load are you controlling?
 * 
 * STANDARD: Simple ON/OFF relay (most common)
 *           - Stays ON until turned OFF
 *           Example: Lights, fans, appliances
 *           
 * TIMED: Auto-off after specified time
 *        - Turns ON, waits, then auto-OFF
 *        Example: Bathroom fan (auto-off after 10 min)
 *        
 * PULSE: Brief ON pulse then auto-OFF
 *        - Turn ON for X milliseconds then OFF
 *        Example: Garage door opener, door lock
 *        
 * DIMMER: PWM control for brightness (0-100%)
 *         - Supports fade in/out
 *         Example: Dimmable lights, motor speed control
 */
enum class RelayType : uint8_t {
  STANDARD = 0,  // Simple ON/OFF
  TIMED    = 1,  // Auto-off after time
  PULSE    = 2,  // Brief pulse
  DIMMER   = 3   // PWM dimming (0-100%)
};

/**
 * Relay Load - What are you controlling? (for reference/debugging)
 */
enum class RelayLoad : uint8_t {
  LIGHT       = 0,  // Light bulb, LED strip
  FAN         = 1,  // Ceiling fan, exhaust fan
  MOTOR       = 2,  // Pump, motor, actuator
  HEATER      = 3,  // Heater, water heater
  AC          = 4,  // Air conditioner
  DOOR        = 5,  // Garage door, gate
  LOCK        = 6,  // Door lock, solenoid
  APPLIANCE   = 7,  // Generic appliance
  OTHER       = 8   // Custom load
};

/**
 * Relay Active Level - Is relay ON when pin is HIGH or LOW?
 */
enum class RelayActiveLevel : uint8_t {
  ACTIVE_HIGH = 0,  // Pin HIGH = relay ON (less common)
  ACTIVE_LOW  = 1   // Pin LOW = relay ON (most relay boards)
};

// Type aliases
using RelayCallback = std::function<void(uint8_t relayId, bool state)>;
using RelayTimerCallback = std::function<void(uint8_t relayId)>;

// ============================================================================
// RELAY CONFIGURATION - Easy to understand!
// ============================================================================

/**
 * RelayConfig - Complete relay configuration
 * 
 * This is what you edit to configure each relay!
 */
struct RelayConfig {
  // Hardware settings
  uint8_t pin;              // Arduino pin number (GPIO)
  RelayActiveLevel active;  // ACTIVE_HIGH or ACTIVE_LOW
  
  // Relay type - Pick ONE
  RelayType type;           // STANDARD, TIMED, PULSE, or DIMMER
  
  // Load type (for reference)
  RelayLoad load;           // What you're controlling
  
  // Timing settings (milliseconds)
  uint32_t timerMs;         // For TIMED: auto-off delay
                            // For PULSE: pulse duration
  
  // Dimmer settings (0-100%)
  uint8_t defaultBrightness; // Default brightness for DIMMER
  uint16_t fadeDurationMs;   // Fade in/out time
  
  // Interlock settings
  bool interlocked;         // True = only one relay ON at a time
  uint8_t interlockGroup;   // Which group (0-15)
  
  // Display name
  const char* label;        // e.g. "Living Room Light", "Garage Door"
  
  // Safety settings
  bool powerOnState;        // State after power-on (true=ON, false=OFF)
  uint32_t maxOnTimeMs;     // Max time relay can stay ON (0=unlimited)
  
  // Constructor with defaults - Super easy!
  RelayConfig(
    uint8_t _pin,
    RelayType _type = RelayType::STANDARD,
    RelayLoad _load = RelayLoad::LIGHT,
    const char* _label = "Relay"
  ) :
    pin(_pin),
    active(RelayActiveLevel::ACTIVE_LOW),  // Most relay boards
    type(_type),
    load(_load),
    timerMs(0),
    defaultBrightness(100),
    fadeDurationMs(1000),
    interlocked(false),
    interlockGroup(0),
    label(_label),
    powerOnState(false),  // Default OFF after power-on
    maxOnTimeMs(0)        // No limit
  {}
};

// ============================================================================
// RELAY HANDLER - Automatic relay management
// ============================================================================

/**
 * NexusRelay - Smart relay handler
 * 
 * Handles all the complicated stuff:
 * - Pin control
 * - State tracking
 * - Timers (auto-off, pulse)
 * - Interlocking
 * - PWM dimming
 * - Fade effects
 */
class NexusRelay {
private:
  RelayConfig config;
  
  // State tracking
  bool currentState;        // Current ON/OFF state
  uint8_t brightness;       // Current brightness (0-100%)
  
  // Timing
  unsigned long timerStart;
  bool timerActive;
  
  // Dimming
  uint8_t targetBrightness;
  uint8_t fadeStartBrightness;
  unsigned long fadeStartTime;
  bool fading;
  
  // Safety
  unsigned long onTime;
  
  // Callbacks
  RelayCallback onStateChange;
  RelayTimerCallback onTimerExpired;
  
  // Static interlock tracking
  static uint16_t interlockStates[16];  // Bitfield for each interlock group
  
public:
  /**
   * Constructor
   */
  NexusRelay(const RelayConfig& cfg)
    : config(cfg),
      currentState(cfg.powerOnState),
      brightness(cfg.defaultBrightness),
      timerStart(0),
      timerActive(false),
      targetBrightness(cfg.defaultBrightness),
      fadeStartBrightness(0),
      fadeStartTime(0),
      fading(false),
      onTime(0)
  {}
  
  /**
   * Initialize relay (call in setup())
   */
  void begin() {
    if (config.type == RelayType::DIMMER) {
      // PWM pin for dimmer
      pinMode(config.pin, OUTPUT);
      setBrightness(config.powerOnState ? config.defaultBrightness : 0);
    } else {
      // Digital pin for relay
      pinMode(config.pin, OUTPUT);
      setState(config.powerOnState);
    }
  }
  
  /**
   * Update relay state (call in loop())
   * Handles timers, fade, safety checks
   */
  void update() {
    // Handle fade
    if (fading && config.type == RelayType::DIMMER) {
      unsigned long elapsed = millis() - fadeStartTime;
      
      if (elapsed >= config.fadeDurationMs) {
        // Fade complete
        brightness = targetBrightness;
        fading = false;
        updatePWM();
      } else {
        // Calculate intermediate brightness
        float progress = (float)elapsed / config.fadeDurationMs;
        brightness = fadeStartBrightness + 
                    (targetBrightness - fadeStartBrightness) * progress;
        updatePWM();
      }
    }
    
    // Handle timer (TIMED and PULSE types)
    if (timerActive && (millis() - timerStart) >= config.timerMs) {
      timerActive = false;
      
      // Auto-off
      setState(false);
      
      // Callback
      if (onTimerExpired) {
        onTimerExpired(config.pin);
      }
    }
    
    // Safety: max on-time check
    if (currentState && config.maxOnTimeMs > 0) {
      if ((millis() - onTime) >= config.maxOnTimeMs) {
        setState(false);  // Emergency shutoff
      }
    }
  }
  
  /**
   * Turn relay ON
   */
  void turnOn() {
    setState(true);
  }
  
  /**
   * Turn relay OFF
   */
  void turnOff() {
    setState(false);
  }
  
  /**
   * Toggle relay state
   */
  void toggle() {
    setState(!currentState);
  }
  
  /**
   * Set relay state (ON/OFF)
   */
  void setState(bool state) {
    // Handle interlock (turn off others in group)
    if (state && config.interlocked) {
      handleInterlock();
    }
    
    currentState = state;
    
    if (config.type == RelayType::DIMMER) {
      // For dimmer, ON = default brightness
      fadeTo(state ? config.defaultBrightness : 0);
    } else {
      // Digital relay
      bool pinState = (config.active == RelayActiveLevel::ACTIVE_HIGH) ? state : !state;
      digitalWrite(config.pin, pinState);
      
      // Start timer if needed
      if (state) {
        if (config.type == RelayType::TIMED || config.type == RelayType::PULSE) {
          timerStart = millis();
          timerActive = true;
        }
        onTime = millis();
      }
    }
    
    // Callback
    if (onStateChange) {
      onStateChange(config.pin, state);
    }
  }
  
  /**
   * Set brightness (for DIMMER type, 0-100%)
   */
  void setBrightness(uint8_t level) {
    if (config.type != RelayType::DIMMER) return;
    
    brightness = constrain(level, 0, 100);
    targetBrightness = brightness;
    currentState = (brightness > 0);
    updatePWM();
    
    if (onStateChange) {
      onStateChange(config.pin, currentState);
    }
  }
  
  /**
   * Fade to brightness (for DIMMER type)
   */
  void fadeTo(uint8_t level, uint16_t durationMs = 0) {
    if (config.type != RelayType::DIMMER) return;
    
    targetBrightness = constrain(level, 0, 100);
    
    // Use config duration if not specified
    if (durationMs == 0) {
      durationMs = config.fadeDurationMs;
    }
    
    if (durationMs == 0) {
      // No fade, instant
      setBrightness(level);
    } else {
      // Start fade
      fadeStartBrightness = brightness;
      fadeStartTime = millis();
      config.fadeDurationMs = durationMs;
      fading = true;
    }
  }
  
  /**
   * Pulse relay (brief ON then OFF)
   */
  void pulse(uint32_t durationMs = 0) {
    if (durationMs == 0) {
      durationMs = config.timerMs > 0 ? config.timerMs : 500;
    }
    
    setState(true);
    timerStart = millis();
    timerActive = true;
    config.timerMs = durationMs;
  }
  
  /**
   * Get current state
   */
  bool getState() const {
    return currentState;
  }
  
  /**
   * Get current brightness (for DIMMER)
   */
  uint8_t getBrightness() const {
    return brightness;
  }
  
  /**
   * Get configuration
   */
  const RelayConfig& getConfig() const {
    return config;
  }
  
  /**
   * Set callbacks
   */
  void onRelayStateChange(RelayCallback callback) {
    onStateChange = callback;
  }
  
  void onRelayTimerExpired(RelayTimerCallback callback) {
    onTimerExpired = callback;
  }

private:
  /**
   * Update PWM output (for DIMMER type)
   */
  void updatePWM() {
    // Map 0-100% to PWM range (0-255)
    uint16_t pwmValue = map(brightness, 0, 100, 0, 255);
    
    // Invert if active low
    if (config.active == RelayActiveLevel::ACTIVE_LOW) {
      pwmValue = 255 - pwmValue;
    }
    
    analogWrite(config.pin, pwmValue);
  }
  
  /**
   * Handle interlock (turn off others in same group)
   */
  void handleInterlock() {
    // Set bit for this relay's group
    interlockStates[config.interlockGroup] = (1 << config.pin);
  }
  
  /**
   * Check if interlocked by another relay
   */
  bool isInterlocked() const {
    if (!config.interlocked) return false;
    
    uint16_t groupState = interlockStates[config.interlockGroup];
    uint16_t myBit = (1 << config.pin);
    
    // If another relay in group is ON, we're interlocked
    return (groupState != 0) && (groupState != myBit);
  }
};

// Initialize static interlock state
uint16_t NexusRelay::interlockStates[16] = {0};

#endif // NEXUS_RELAY_H
