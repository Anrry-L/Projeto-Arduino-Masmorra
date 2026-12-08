#include <Servo.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <EEPROM.h>

Servo servoX;
Servo servoY;
LiquidCrystal_I2C lcd(0x27, 16, 2);

// ---------- Pinos ----------
int joystickX = A0;
int joystickY = A1;
const int BOLA_PIN = 4;   // D0 do sensor infravermelho (LOW = detectou a bolinha)
const int SOM_PIN  = 8;   // caixa de som / buzzer

// ---------- Configurações ----------
const bool APAGAR_RECORDE = false;          // coloque true, envie o código uma vez e volte para false
const int  ZONA_INICIO = 80;                // quanto o joystick precisa sair do centro para iniciar o timer
const unsigned long TEMPO_PARABENS = 4000;  // tempo (ms) da tela de parabéns
const unsigned long MIN_JOGO = 500;         // ignora detecções nos primeiros 500 ms (evita falso alarme)
const unsigned long SEM_RECORDE = 0xFFFFFFFFUL;

// ---------- Estados do jogo ----------
enum Estado { ESPERANDO, JOGANDO, PARABENS };
Estado estado = ESPERANDO;

unsigned long recorde = SEM_RECORDE;
unsigned long inicioJogo = 0;
unsigned long tempoFinal = 0;
unsigned long inicioParabens = 0;
unsigned long ultimaAtualizacao = 0;

// ---------- Joystick / servos ----------
int rawX, rawY;
int leituraX, leituraY;
int anguloX, anguloY;
int ultimoAnguloX = -1;
int ultimoAnguloY = -1;

// ---------- Sensor da bolinha (via interrupção) ----------
// A interrupção "guarda" a passagem da bolinha mesmo se o código
// estiver ocupado escrevendo no LCD naquele instante.
volatile bool bolaDetectada = false;

ISR(PCINT2_vect) {                       // pinos 0 a 7 (usamos só o 4)
  if (digitalRead(BOLA_PIN) == LOW) {    // se o seu módulo der HIGH ao detectar, troque por HIGH
    bolaDetectada = true;
  }
}

// ---------- Funções do LCD ----------
// Escreve um texto na linha e apaga o resto dela
void linha(uint8_t l, const char *texto) {
  char buf[17];
  snprintf(buf, sizeof(buf), "%-16s", texto);
  lcd.setCursor(0, l);
  lcd.print(buf);
}

// Converte milissegundos em texto, ex: 12345 -> "12.3s"
void tempoTexto(unsigned long ms, char *saida, size_t tam) {
  snprintf(saida, tam, "%lu.%lus", ms / 1000UL, (ms % 1000UL) / 100UL);
}

void mostrarRecorde() {
  linha(0, "Recorde:");
  if (recorde == SEM_RECORDE) {
    linha(1, "--");
  } else {
    char t[12];
    tempoTexto(recorde, t, sizeof(t));
    linha(1, t);
  }
}

void mostrarLinhaRecordeJogando() {
  char t[12];
  char b[17];
  if (recorde == SEM_RECORDE) {
    linha(1, "Recorde: --");
  } else {
    tempoTexto(recorde, t, sizeof(t));
    snprintf(b, sizeof(b), "Recorde: %s", t);
    linha(1, b);
  }
}

void mostrarTempoAtual() {
  char t[12];
  char b[17];
  tempoTexto(millis() - inicioJogo, t, sizeof(t));
  snprintf(b, sizeof(b), "Tempo: %s", t);
  linha(0, b);
}

void mostrarParabens() {
  char t[12];
  char b[17];
  tempoTexto(tempoFinal, t, sizeof(t));
  snprintf(b, sizeof(b), "tempo foi:%6s", t);
  linha(0, "Parabens, seu");
  linha(1, b);
}

// ---------- Início e fim da partida ----------
void iniciarJogo() {
  estado = JOGANDO;
  inicioJogo = millis();
  noInterrupts();
  bolaDetectada = false;
  interrupts();
  tone(SOM_PIN, 800, 100);
  mostrarLinhaRecordeJogando();
  mostrarTempoAtual();
  ultimaAtualizacao = millis();
}

void finalizarJogo() {
  tempoFinal = millis() - inicioJogo;

  if (tempoFinal < recorde) {      // novo recorde (ou primeiro tempo)
    recorde = tempoFinal;
    EEPROM.put(0, recorde);        // guarda mesmo desligando a energia
  }

  estado = PARABENS;
  inicioParabens = millis();
  mostrarParabens();

  tone(SOM_PIN, 1500, 200);
  delay(250);
  tone(SOM_PIN, 2000, 400);
}

// ---------- Setup ----------
void setup() {
  servoX.attach(6);
  servoY.attach(9);
  pinMode(BOLA_PIN, INPUT);
  pinMode(SOM_PIN, OUTPUT);

  // Interrupção por mudança de nível no pino 4
  PCICR  |= (1 << PCIE2);
  PCMSK2 |= (1 << PCINT20);

  if (APAGAR_RECORDE) {
    EEPROM.put(0, SEM_RECORDE);
  }
  EEPROM.get(0, recorde);          // EEPROM vazia = 0xFFFFFFFF = sem recorde

  lcd.init();
  lcd.backlight();

  linha(0, "LABIRINTO");
  linha(1, "Iniciando...");
  delay(1500);

  servoX.write(90);
  servoY.write(90);

  mostrarRecorde();
}

// ---------- Loop ----------
void loop() {
  // --- Joystick -> servos ---
  rawX = analogRead(joystickX);
  rawY = analogRead(joystickY);

  leituraX = rawX;
  leituraY = rawY;

  if (leituraX > 490 && leituraX < 535) {
    leituraX = 512;
  }
  if (leituraY > 490 && leituraY < 535) {
    leituraY = 512;
  }

  anguloX = map(leituraX, 0, 1023, 0, 180);
  anguloY = map(leituraY, 0, 1023, 0, 180);

  if (anguloX != ultimoAnguloX) {
    servoX.write(anguloX);
    ultimoAnguloX = anguloX;
  }
  if (anguloY != ultimoAnguloY) {
    servoY.write(anguloY);
    ultimoAnguloY = anguloY;
  }

  // --- Lógica do jogo ---
  switch (estado) {

    case ESPERANDO:
      // O timer começa quando o jogador mexe o joystick
      if (abs(rawX - 512) > ZONA_INICIO || abs(rawY - 512) > ZONA_INICIO) {
        iniciarJogo();
      }
      break;

    case JOGANDO:
      if (bolaDetectada) {
        bolaDetectada = false;
        if (millis() - inicioJogo > MIN_JOGO) {
          finalizarJogo();
          break;
        }
      }
      // Atualiza o timer na tela 10 vezes por segundo
      if (millis() - ultimaAtualizacao >= 100) {
        mostrarTempoAtual();
        ultimaAtualizacao = millis();
      }
      break;

    case PARABENS:
      // Depois de alguns segundos, fica mostrando o recorde
      if (millis() - inicioParabens >= TEMPO_PARABENS) {
        estado = ESPERANDO;
        mostrarRecorde();
      }
      break;
  }

  delay(5);
}