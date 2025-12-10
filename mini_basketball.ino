#include <LiquidCrystal.h>
#include <Servo.h>

// GPIO pins
#define COIN_IRSENSOR_PIN 4
#define CATAPULT_IRSENSOR_PIN 2
#define BASKET_IRSENSOR_PIN 3
#define CATAPULT_POT_PIN A7
#define CATAPULT_SERVO_PIN 5
#define BASKET_SERVO_PIN 6

// PlAY and GAME_OVER timer durations
#define PLAY_TIMER_SECS 30
#define GAME_OVER_TIMER_SECS 5

// Basket servo speed and step values
#define BASKET_MIN_ANG 0
#define BASKET_MAX_ANG 180
#define BASKET_STEP 1
#define BASKET_INTERVAL_MS 35 // how fast basket moves

#define DEBOUNCE_MS 1000 // debouncing time for IR sensors to prevent multiple reads

// RS, E, D4, D5, D6, D7
LiquidCrystal lcd(7, 8, 9, 10, 11, 12);

Servo catapultServo;
Servo basketServo;

enum GameState {IDLE, PLAY, GAME_OVER};
volatile GameState gameState;

int highScore = 0;

// IR sensor variables for ISRs
volatile bool coinInserted = false;
volatile bool ballShot = false;
volatile bool basketMade = false;
volatile uint8_t numBallsShot = 0;
volatile uint8_t numBasketsMade = 0;

// Timer variables
unsigned long timerDur = 0; // ms
unsigned long timerStart = 0;
bool timerDone = true;
bool timerSecPassed = false;
int timerSecsLeft = 0;

// Basket angle and direction variables
int basketAng = 0; // current angle
int basketDir = 1; // 1 = going left, -1 = going right
unsigned long prevBasketMoveTime = 0;

// IR sensor variables for debouncing
volatile unsigned long prevBallShotTime = 0;
volatile unsigned long prevBasketMadeTime = 0;

// LCD Refresh Rate variable
unsigned long prevLCDRefreshTime = 0;

// ISRs for IR sensors
ISR(PCINT2_vect) { 
  // Pin-change interrupt
  if (gameState != IDLE) return; // only care if we are in IDLE state

  if (!(PIND & (1 << PIND4))) coinInserted = true; // checking if D4 went 1 -> 0 (active low)
}

void ballShot_ISR() { 
  // Traditional interrupt
  if (gameState != PLAY) return; // only care if we are in PLAY state

  // Debouncing to prevent multiple reads
  unsigned long now = millis();
  if (now - prevBallShotTime < DEBOUNCE_MS) return;

  prevBallShotTime = now;

  numBallsShot++;
  ballShot = true;
}

void basketMade_ISR() { 
  if (gameState != PLAY) return; // only care if we are in PLAY state

  // Debouncing to prevent multiple reads
  unsigned long now = millis();
  if (now - prevBasketMadeTime < DEBOUNCE_MS) return;

  prevBasketMadeTime = now;

  numBasketsMade++;
  basketMade = true;
}

void startTimer(unsigned long seconds) {
  // Start timer function: logs duration, start time, seconds left, and sets timer to running
  timerDur = seconds * 1000UL;
  timerStart = millis();
  timerSecsLeft = seconds;
  timerDone = false;
  timerSecPassed = false;
}

void runTimer() {
  // Run timer function: tracks seconds passed and when timer is done
  if (timerDone) return; 
  
  unsigned long elapsed = millis() - timerStart;
  if (elapsed >= timerDur) { // if time is up, set timer to done
    timerDone = true;

    if (timerSecsLeft != 0) { // one last update for the LCD
      timerSecsLeft = 0;
      timerSecPassed = true;
    } 
    else timerSecPassed = false;
  }
  else { // else if time is not up, update if second has passed
    int currTimeLeft = (timerDur - elapsed) / 1000; // only changes when second has passed 
    int prevTimeLeft = timerSecsLeft;

    if (currTimeLeft != prevTimeLeft) { // if one second has passed
      timerSecsLeft = currTimeLeft;
      timerSecPassed = true;
    } 
    else timerSecPassed = false;
  }
}

void rotateCatapult() {
  // Rotate catapult function: reads from potentiometer, maps to servo range, and writes to servo
  int catapultPotVal = analogRead(CATAPULT_POT_PIN);
  int catapultAng = map(catapultPotVal, 0, 1023, 0, 180);
  catapultServo.write(catapultAng);
}

void rotateBasket() {
  // Rotate basket function: rotates basket for specific step at specific speed, reverses direction and angle if at limits
  unsigned long now = millis();
  if (now - prevBasketMoveTime < BASKET_INTERVAL_MS) { // controls speed of basket rotation
    return;
  }
  prevBasketMoveTime = now;

  basketAng += basketDir * BASKET_STEP; // step angle

  // Hit limits: clamp and reverse direction
  if (basketAng >= BASKET_MAX_ANG) {
    basketAng = BASKET_MAX_ANG;
    basketDir = -1;
  } 
  else if (basketAng <= BASKET_MIN_ANG) {
    basketAng = BASKET_MIN_ANG;
    basketDir = 1;
  }
  basketServo.write(basketAng);
}

void updateLCD() {
  // Update LCD function: updates LCD based on current state
  if (gameState == IDLE) { // if in IDLE state, show insert penny and high score
    lcd.clear();

    lcd.setCursor(0, 0);
    lcd.print("Insert penny");

    lcd.setCursor(0, 1);
    lcd.print("High score: ");
    lcd.print(highScore);
  }  
  else if (gameState == PLAY) { // else if in PLAY state, show time left and made baskets
    lcd.clear();

    lcd.setCursor(0, 0);
    lcd.print("Time left: ");
    lcd.print(timerSecsLeft);

    lcd.setCursor(0, 1);
    lcd.print("Made: ");
    lcd.print(numBasketsMade);
  }
  else if (gameState == GAME_OVER) { // else if in GAME_OVER state, show score and missed baskets
    lcd.clear();

    lcd.setCursor(0, 0);
    lcd.print("Times up!");

    lcd.setCursor(0, 1);
    lcd.print("Score: ");
    lcd.print(numBasketsMade);
    lcd.print(" Miss: ");
    lcd.print(numBallsShot - numBasketsMade);
  }
}

void setup() {
  // Configure IR sensors as inputs
  pinMode(COIN_IRSENSOR_PIN, INPUT);
  pinMode(CATAPULT_IRSENSOR_PIN, INPUT);
  pinMode(BASKET_IRSENSOR_PIN, INPUT);

  // Set up traditional interrupts for catapult and basket IR sensors (only two of these can be used)
  attachInterrupt(digitalPinToInterrupt(CATAPULT_IRSENSOR_PIN), ballShot_ISR, FALLING);
  attachInterrupt(digitalPinToInterrupt(BASKET_IRSENSOR_PIN), basketMade_ISR, FALLING);
  
  // Pin-change Interrupt for coin IR sensor
  PCICR |= (1 << PCIE2); // enable pin change interrupt for PORTD group (D0–D7)
  PCMSK2 |= (1 << PCINT20); // enable pin-change on D4 (PCINT20)
  PCIFR |= (1 << PCIF2); // clear any pending flag

  // Set up catapult and basket servos
  catapultServo.attach(CATAPULT_SERVO_PIN);
  basketServo.attach(BASKET_SERVO_PIN);

  gameState = IDLE; // initial state of the game
  
  // LCD will show insert penny and high score on start-up
  lcd.begin(2, 16);
  updateLCD();
}

void loop() {
  switch (gameState) {
    case IDLE:      
      if (coinInserted) { // if coin is inserted, change to PLAY state, reset ball shots and made baskets, and start timer
        gameState = PLAY;
        numBallsShot = 0;
        numBasketsMade = 0;
        startTimer(PLAY_TIMER_SECS);
        coinInserted = false;
      }
      break;

    case PLAY:
      if (!timerDone) { // if timer is not done, rotate catapult, rotate basket, and run the timer
        rotateCatapult();
        rotateBasket();
        runTimer();

        if (timerSecPassed || ballShot || basketMade) { // if second passed or ball is shot or basket is made, update the LCD
          updateLCD();
          timerSecPassed = false;
          ballShot = false;
          basketMade = false;
        }
      }
      else { // else if timer is done, change to GAME_OVER state, update LCD with score and missed shots, and start timer
        gameState = GAME_OVER;
        updateLCD();
        startTimer(GAME_OVER_TIMER_SECS);
      }
      break;

    case GAME_OVER:
      if (!timerDone) { // if timer is not done, run the timer
        runTimer();
      }
      else { // else if timer is done, go to IDLE state, update high score, and update LCD
        gameState = IDLE;
        if (numBasketsMade > highScore) highScore = numBasketsMade;
        updateLCD();
      }
      break;

    default:
      break;
  }
}