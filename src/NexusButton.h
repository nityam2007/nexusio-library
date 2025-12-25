/**
 * NexusButton.h - Modular Button Input Handler
 * 
 * Super flexible button system for ANY switch type!
 * Perfect for noobs - just pick your switch type and go!
 * 
 * Supports:
 * - Momentary switches (doorbell, push button)
 * - Toggle switches (flip switch, rocker switch)
 * - Latching switches (on/off switch with physical positions)
 * 
 * Version: 1.4.0
 */

#ifndef NEXUS_BUTTON_H
#define NEXUS_BUTTON_H

#include <Arduino.h>
#include <functional>

// ============================================================================
// BUTTON TYPE ALIASES - Makes code readable!
// ============================================================================

/**
 * Button Mode - What kind of switch are you using?
 * 
 * MOMENTARY: Push button, doorbell button, tactile switch
 *            - Sends command when PRESSED
 *            - Sends command when RELEASED (optional)
 *            Example: Push to turn ON, release to turn OFF (flashlight)
 *            
 * TOGGLE: Any button that FLIPS state each press
 *         - Each press toggles between ON/OFF
 *         - Works with momentary buttons used as toggle
 *         Example: Press once = ON, press again = OFF (room light)
 *         
 * LATCHING: Physical ON/OFF switch, rocker switch
 *           - Switch position = actual state
 *           - ON position = ON, OFF position = OFF
 *           Example: Wall switch, toggle switch with two positions
 */
enum class ButtonMode : uint8_t {
  MOMENTARY = 0,   // Press = action, release = action (optional)
  TOGGLE    = 1,   // Each press flips ON/OFF state
  LATCHING  = 2    // Physical switch position = state
};

/**
 * Button Action - When should button send command?
 */
enum class ButtonAction : uint8_t {
  ON_PRESS     = 0,  // Send command when button pressed
  ON_RELEASE   = 1,  // Send command when button released
  ON_BOTH      = 2,  // Send command on press AND release
  ON_LONG_PRESS = 3  // Send command on long press (hold > 1 sec)
};

/**
 * Button Command - What to send when button activates?
 */
enum class ButtonCommand : uint8_t {
  TOGGLE = 0,  // Toggle target relay ON/OFF
  SET_ON = 1,  // Always turn ON
  SET_OFF = 2, // Always turn OFF
  PULSE = 3    // Turn ON briefly then OFF (for garage doors, etc)
};

// Type aliases for readability
using ButtonCallback = std::function<void(uint8_t buttonId, bool state)>;
using CommandCallback = std::function<void(uint32_t targetNode, uint8_t targetEp, ButtonCommand cmd)>;

// ============================================================================
// BUTTON CONFIGURATION - Easy to understand!
// ============================================================================

/**
 * ButtonConfig - Complete button configuration
 * 
 * This is what you edit to configure each button!
 */
struct ButtonConfig {
  // Hardware settings
  uint8_t pin;              // Arduino pin number (e.g. 4, 5, 12, 14)
  bool activeLow;           // true = button connects to GND when pressed
                            // false = button connects to VCC when pressed
  
  // Switch type - Pick ONE
  ButtonMode mode;          // MOMENTARY, TOGGLE, or LATCHING
  
  // When to trigger - Pick ONE (unless mode = MOMENTARY with ON_BOTH)
  ButtonAction action;      // ON_PRESS, ON_RELEASE, ON_BOTH, ON_LONG_PRESS
  
  // What command to send - Pick ONE
  ButtonCommand command;    // TOGGLE, SET_ON, SET_OFF, PULSE
  
  // Timing settings (in milliseconds)
  uint16_t debounceMs;      // Debounce delay (default: 50ms)
  uint16_t longPressMs;     // Long press threshold (default: 1000ms)
  uint16_t pulseMs;         // Pulse duration for PULSE command (default: 500ms)
  
  // Binding - Where does this button control?
  uint32_t targetNode;      // Target device ID (0 = not bound)
  uint8_t targetEp;         // Target endpoint (relay number)
  
  // Display name (for debugging/UI)
  const char* label;        // e.g. "Living Room Light", "Garage Door"
  
  // Constructor with defaults - Super easy to use!
  ButtonConfig(
    uint8_t _pin, 
    ButtonMode _mode = ButtonMode::TOGGLE,
    ButtonCommand _command = ButtonCommand::TOGGLE,
    const char* _label = "Button"
  ) : 
    pin(_pin),
    activeLow(true),              // Most buttons connect to GND
    mode(_mode),
    action(ButtonAction::ON_PRESS),
    command(_command),
    debounceMs(50),
    longPressMs(1000),
    pulseMs(500),
    targetNode(0),
    targetEp(0),
    label(_label)
  {}
};

// ============================================================================
// BUTTON HANDLER - Automatic button management
// ============================================================================

/**
 * NexusButton - Smart button handler
 * 
 * Handles all the complicated stuff:
 * - Debouncing
 * - Long press detection
 * - State tracking
 * - Automatic command sending
 */
class NexusButton {
private:
  ButtonConfig config;
  
  // State tracking
  bool currentState;        // Current physical state (after debounce)
  bool lastRawState;        // Last raw reading
  bool toggleState;         // For TOGGLE mode: current ON/OFF state
  
  // Timing
  unsigned long lastDebounceTime;
  unsigned long pressStartTime;
  bool longPressTriggered;
  
  // Callbacks
  ButtonCallback onStateChange;
  CommandCallback onCommand;
  
public:
  /**
   * Constructor
   */
  NexusButton(const ButtonConfig& cfg) 
    : config(cfg),
      currentState(cfg.activeLow ? HIGH : LOW),
      lastRawState(cfg.activeLow ? HIGH : LOW),
      toggleState(false),
      lastDebounceTime(0),
      pressStartTime(0),
      longPressTriggered(false)
  {}
  
  /**
   * Initialize button (call in setup())
   */
  void begin() {
    pinMode(config.pin, config.activeLow ? INPUT_PULLUP : INPUT);
    currentState = digitalRead(config.pin);
    lastRawState = currentState;
  }
  
  /**
   * Update button state (call in loop())
   * Returns true if button triggered an action
   */
  bool update() {
    bool rawState = digitalRead(config.pin);
    bool triggered = false;
    
    // Debouncing
    if (rawState != lastRawState) {
      lastDebounceTime = millis();
    }
    lastRawState = rawState;
    
    // Check if debounce period passed
    if ((millis() - lastDebounceTime) > config.debounceMs) {
      bool newState = rawState;
      
      // Invert if active low
      bool pressed = config.activeLow ? (newState == LOW) : (newState == HIGH);
      bool wasPressed = config.activeLow ? (currentState == LOW) : (currentState == HIGH);
      
      // State changed?
      if (newState != currentState) {
        currentState = newState;
        
        // Call state change callback
        if (onStateChange) {
          onStateChange(config.pin, pressed);
        }
        
        // Handle based on mode
        switch (config.mode) {
          case ButtonMode::MOMENTARY:
            triggered = handleMomentary(pressed);
            break;
            
          case ButtonMode::TOGGLE:
            triggered = handleToggle(pressed);
            break;
            
          case ButtonMode::LATCHING:
            triggered = handleLatching(pressed);
            break;
        }
      }
      
      // Long press detection (only for MOMENTARY mode)
      if (config.mode == ButtonMode::MOMENTARY && pressed) {
        if (pressStartTime == 0) {
          pressStartTime = millis();
        } else if (!longPressTriggered && 
                   (millis() - pressStartTime) > config.longPressMs &&
                   config.action == ButtonAction::ON_LONG_PRESS) {
          longPressTriggered = true;
          triggered = true;
          sendCommand();
        }
      } else {
        pressStartTime = 0;
        longPressTriggered = false;
      }
    }
    
    return triggered;
  }
  
  /**
   * Bind button to a relay
   */
  void bindTo(uint32_t nodeId, uint8_t endpoint) {
    config.targetNode = nodeId;
    config.targetEp = endpoint;
  }
  
  /**
   * Get current configuration
   */
  const ButtonConfig& getConfig() const {
    return config;
  }
  
  /**
   * Set callbacks
   */
  void onButtonStateChange(ButtonCallback callback) {
    onStateChange = callback;
  }
  
  void onButtonCommand(CommandCallback callback) {
    onCommand = callback;
  }
  
  /**
   * Get current toggle state (for TOGGLE mode)
   */
  bool getToggleState() const {
    return toggleState;
  }

private:
  /**
   * Handle MOMENTARY button press
   */
  bool handleMomentary(bool pressed) {
    bool shouldTrigger = false;
    
    switch (config.action) {
      case ButtonAction::ON_PRESS:
        shouldTrigger = pressed;
        break;
        
      case ButtonAction::ON_RELEASE:
        shouldTrigger = !pressed;
        break;
        
      case ButtonAction::ON_BOTH:
        shouldTrigger = true;
        break;
        
      case ButtonAction::ON_LONG_PRESS:
        // Handled separately in update()
        shouldTrigger = false;
        break;
    }
    
    if (shouldTrigger && config.action != ButtonAction::ON_LONG_PRESS) {
      sendCommand();
      return true;
    }
    
    return false;
  }
  
  /**
   * Handle TOGGLE button press
   */
  bool handleToggle(bool pressed) {
    // Only trigger on press (not release)
    if (pressed && config.action == ButtonAction::ON_PRESS) {
      toggleState = !toggleState;
      sendCommand();
      return true;
    }
    return false;
  }
  
  /**
   * Handle LATCHING switch
   */
  bool handleLatching(bool pressed) {
    // For latching, state = switch position
    sendCommand();
    return true;
  }
  
  /**
   * Send command to bound relay
   */
  void sendCommand() {
    if (config.targetNode != 0 && onCommand) {
      onCommand(config.targetNode, config.targetEp, config.command);
    }
  }
};

#endif // NEXUS_BUTTON_H
