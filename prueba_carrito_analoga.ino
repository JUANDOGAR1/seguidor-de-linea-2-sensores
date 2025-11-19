// Carrito ESP32 + Dabble (GamePad) + Seguidor de línea (2 sensores extremos + giro sobre el eje)

#include <Arduino.h>
#include <DabbleESP32.h>

// ==================== PINES MOTORES ====================
#define EnA 23   // PWM Motor DERECHO
#define In1 22   // IN1 Motor Derecho
#define In2 19   // IN2 Motor Derecho
#define In3 25   // IN3 Motor Izquierdo
#define In4 26   // IN4 Motor Izquierdo
#define EnB 27   // PWM Motor IZQUIERDO

// ==================== PINES SENSORES LÍNEA (SOLO EXTREMOS) ====================
// Izquierda y derecha
#define S_LEFT   4
#define S_RIGHT  2
// La línea debe ir ENTRE estos dos sensores cuando está centrado

// ==================== PWM ESP32 ====================
#define PWM_FREQ 30000   // 30 kHz
#define PWM_BITS 8       // 0–255
#define CH_A 0           // Canal PWM Motor Derecho
#define CH_B 1           // Canal PWM Motor Izquierdo

// ==================== VELOCIDADES ====================
int Vel_Base    = 180;    // Velocidad base cuando va recto
int Vel_Min     = 160;    // Velocidad mínima para que no se queden sin fuerza
int Vel_Manual  = 255;    // Velocidad en modo manual (GamePad)
int Vel_Spin    = 220;    // Velocidad para giro sobre el eje (spin en curvas fuertes)

// Estado lógico para "línea detectada"
// Si tus sensores devuelven 1 sobre negro, cámbialo a HIGH
const int LINE_STATE = LOW;

// ==================== WIGGLE (ZIG-ZAG EN CENTRO) ====================
bool wiggleDir = false;                 // false = un lado, true = el otro
unsigned long lastWiggleTime = 0;
const unsigned long wigglePeriod = 100; // tiempo para cambiar de lado (ms)

// =======================================================
//       FUNCIÓN DE CONTROL DE MOTORES
// =======================================================
void Motor_controller(int vel_derecha, int vel_izquierda, char command = 'M') {
  vel_derecha   = constrain(vel_derecha,   0, 255);
  vel_izquierda = constrain(vel_izquierda, 0, 255);

  switch (command) {
    case 'F': // Adelante (manual)
      digitalWrite(In1, HIGH);
      digitalWrite(In2, LOW);
      digitalWrite(In3, HIGH);
      digitalWrite(In4, LOW);
      break;

    case 'B': // Atrás (manual)
      digitalWrite(In1, LOW);
      digitalWrite(In2, HIGH);
      digitalWrite(In3, LOW);
      digitalWrite(In4, HIGH);
      break;

    case 'R': // Giro derecha sobre el eje (manual / seguidor)
      // Motor derecho hacia atrás, izquierdo hacia adelante
      digitalWrite(In1, LOW);
      digitalWrite(In2, HIGH);
      digitalWrite(In3, HIGH);
      digitalWrite(In4, LOW);
      break;

    case 'L': // Giro izquierda sobre el eje (manual / seguidor)
      // Motor derecho hacia adelante, izquierdo hacia atrás
      digitalWrite(In1, HIGH);
      digitalWrite(In2, LOW);
      digitalWrite(In3, LOW);
      digitalWrite(In4, HIGH);
      break;

    case 'S': // Stop
      digitalWrite(In1, LOW);
      digitalWrite(In2, LOW);
      digitalWrite(In3, LOW);
      digitalWrite(In4, LOW);
      vel_derecha   = 0;
      vel_izquierda = 0;
      break;

    case 'M': // Seguidor de línea (adelante normal)
    default:
      digitalWrite(In1, HIGH);
      digitalWrite(In2, LOW);
      digitalWrite(In3, HIGH);
      digitalWrite(In4, LOW);
      break;
  }

  ledcWrite(CH_A, vel_derecha);
  ledcWrite(CH_B, vel_izquierda);
}

// =======================================================
//       SEGUIDOR DE LÍNEA – 2 SENSORES + GIRO SOBRE EJE
//       Línea va ENTRE los sensores
// =======================================================
void seguirLinea() {
  int sL = digitalRead(S_LEFT);
  int sR = digitalRead(S_RIGHT);

  bool leftOn  = (sL == LINE_STATE);   // true si sensor izquierdo pisa la línea
  bool rightOn = (sR == LINE_STATE);   // true si sensor derecho pisa la línea

  Serial.print("[SENS] L=");
  Serial.print(sL);
  Serial.print(" R=");
  Serial.println(sR);

  // CASO 1: CENTRADO → ningún sensor pisa la línea
  // Línea va entre los dos sensores
  if (!leftOn && !rightOn) {
    Serial.println("[LINEA] CENTRADO (entre sensores) -> Recto con wiggle");

    // Wiggle suave para que no vaya rígido
    unsigned long ahora = millis();
    if (ahora - lastWiggleTime > wigglePeriod) {
      wiggleDir = !wiggleDir;
      lastWiggleTime = ahora;
    }

    int wiggleAmp = 30;  // cuánto ladea (ajusta a gusto)
    int vel_derecha, vel_izquierda;

    if (wiggleDir) {
      vel_derecha   = Vel_Base + wiggleAmp;
      vel_izquierda = Vel_Base - wiggleAmp;
    } else {
      vel_derecha   = Vel_Base - wiggleAmp;
      vel_izquierda = Vel_Base + wiggleAmp;
    }

    vel_derecha   = constrain(vel_derecha,   Vel_Min, 255);
    vel_izquierda = constrain(vel_izquierda, Vel_Min, 255);

    Motor_controller(vel_derecha, vel_izquierda, 'M');
    Serial.print("[VEL] CENTRO VD=");
    Serial.print(vel_derecha);
    Serial.print(" VI=");
    Serial.println(vel_izquierda);
    return;
  }

  // CASO 2: SOLO sensor izquierdo pisa la línea
  // Línea está debajo del sensor izquierdo → el carro se ha ido hacia la IZQUIERDA
  // Corregimos con giro sobre el eje hacia la DERECHA
  if (leftOn && !rightOn) {
    Serial.println("[LINEA] IZQ pisando -> GIRO SOBRE EJE DERECHA");
    Motor_controller(Vel_Spin+35, Vel_Spin-35, 'R');  // gira casi en su sitio
    return;
  }

  // CASO 3: SOLO sensor derecho pisa la línea
  // Línea está debajo del sensor derecho → el carro se ha ido hacia la DERECHA
  // Corregimos con giro sobre el eje hacia la IZQUIERDA
  if (!leftOn && rightOn) {
    Serial.println("[LINEA] DER pisando -> GIRO SOBRE EJE IZQUIERDA");
    Motor_controller(Vel_Spin-35, Vel_Spin+35, 'L');  // gira casi en su sitio
    return;
  }

  // CASO 4: AMBOS sensores pisan la línea
  // Cruce o línea muy gruesa → avanzar recto
  if (leftOn && rightOn) {
    Serial.println("[LINEA] AMBOS pisando -> Recto");
    int vel_derecha   = Vel_Base;
    int vel_izquierda = Vel_Base;

    vel_derecha   = constrain(vel_derecha,   Vel_Min, 255);
    vel_izquierda = constrain(vel_izquierda, Vel_Min, 255);

    Motor_controller(vel_derecha, vel_izquierda, 'M');
    Serial.print("[VEL] AMBOS VD=");
    Serial.print(vel_derecha);
    Serial.print(" VI=");
    Serial.println(vel_izquierda);
    return;
  }
}

// =======================================================
//                      SETUP
// =======================================================
void setup() {
  Serial.begin(115200);
  delay(1000);

  Serial.println("========== INICIO ==========");
  Serial.println("Dabble + Seguidor de linea (2 sensores extremos + giro sobre eje)");

  Dabble.begin("Dogar_Movil");
  Serial.println("Dabble (BLE) iniciado.");

  // Pines motores
  pinMode(In1, OUTPUT);
  pinMode(In2, OUTPUT);
  pinMode(In3, OUTPUT);
  pinMode(In4, OUTPUT);
  pinMode(EnA, OUTPUT);
  pinMode(EnB, OUTPUT);

  // Pines sensores (solo extremos)
  pinMode(S_LEFT,  INPUT);
  pinMode(S_RIGHT, INPUT);

  // PWM
  ledcSetup(CH_A, PWM_FREQ, PWM_BITS);
  ledcAttachPin(EnA, CH_A);

  ledcSetup(CH_B, PWM_FREQ, PWM_BITS);
  ledcAttachPin(EnB, CH_B);

  // Motores detenidos al inicio
  Motor_controller(0, 0, 'S');
  Serial.println("Setup completo.");
}

// =======================================================
//                      LOOP
// =======================================================
void loop() {
  Dabble.processInput();

  bool controlManual = false;

  // --------- MODO MANUAL (GamePad) ----------
  if (GamePad.isUpPressed()) {
    Motor_controller(Vel_Manual, Vel_Manual, 'F');
    controlManual = true;
  } 
  else if (GamePad.isDownPressed()) {
    Motor_controller(Vel_Manual, Vel_Manual, 'B');
    controlManual = true;
  }
  else if (GamePad.isLeftPressed()) {
    Motor_controller(Vel_Manual, Vel_Manual, 'L');
    controlManual = true;
  }
  else if (GamePad.isRightPressed()) {
    Motor_controller(Vel_Manual, Vel_Manual, 'R');
    controlManual = true;
  }

  if (controlManual) {
    Serial.println("[MODO] Manual GamePad");
  } else {
    // --------- MODO SEGUIDOR DE LÍNEA (2 SENSORES) ----------
    Serial.println("[MODO] Seguidor de linea (2 sensores + spin)");
    seguirLinea();
  }

  delay(60);   // refresco rápido para buena respuesta
}
