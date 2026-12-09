/*
 * =====================================================================
 *  LABIRINTO COM JOYSTICK, SERVOS E CRONÔMETRO (Arduino Uno)
 * =====================================================================
 *
 *  O QUE O PROJETO FAZ
 *  - Um joystick controla dois servos (eixo X e eixo Y) que inclinam a
 *    plataforma de um labirinto onde rola uma bolinha de gude.
 *  - Quando o jogador mexe o joystick, um cronômetro começa e aparece
 *    no LCD ("Tempo: X.Xs").
 *  - Quando a bolinha passa pelo sensor infravermelho (buraco final),
 *    o cronômetro para e o LCD mostra "Parabens, seu tempo foi: X.Xs".
 *  - O melhor tempo (recorde) fica salvo na memória EEPROM, então
 *    continua mesmo com o aparelho desligado.
 *  - Segurar o botão do joystick (com o jogo parado) apaga o recorde.
 *
 *  LIGAÇÕES (pinos do Arduino Uno)
 *    Joystick VRx ........ A0
 *    Joystick VRy ........ A1
 *    Joystick SW (botão) . D2   (usa resistor interno, liga no GND)
 *    Sensor da bolinha D0  D4   (LOW = bolinha detectada)
 *    Caixa de som (+) .... D8
 *    Servo X (sinal) ..... D6
 *    Servo Y (sinal) ..... D9
 *    LCD I2C SDA ......... A4
 *    LCD I2C SCL ......... A5
 *
 *  ENERGIA
 *    - Uno: fonte de parede 9V (jack) ou outra fonte de 7 a 12V.
 *    - Servos: fonte separada de 5V (power bank), NÃO o 5V do Uno.
 *    - O GND da fonte dos servos deve ser ligado ao GND do Uno.
 *
 *  BIBLIOTECAS
 *    Servo, Wire, EEPROM (já vêm com a IDE) e LiquidCrystal_I2C
 *    (instalar em Sketch > Incluir Biblioteca > Gerenciar Bibliotecas).
 *
 *  ESTADOS DO JOGO
 *    ESPERANDO -> o joystick saiu do centro      -> JOGANDO
 *    JOGANDO   -> a bolinha passou pelo sensor   -> PARABENS
 *    PARABENS  -> passaram 4 segundos            -> ESPERANDO
 * =====================================================================
 */

#include <Servo.h>              // controle dos servos
#include <Wire.h>               // comunicação I2C (usada pelo LCD)
#include <LiquidCrystal_I2C.h>  // controle do LCD com módulo I2C
#include <EEPROM.h>             // memória que não se apaga ao desligar

// ---------- Objetos ----------
Servo servoX;                           // servo do eixo X
Servo servoY;                           // servo do eixo Y
LiquidCrystal_I2C lcd(0x27, 16, 2);     // LCD 16 colunas x 2 linhas, endereço 0x27
                                        // (alguns módulos usam 0x3F)

// ---------- Pinos ----------
int joystickX = A0;       // eixo X do joystick (leitura analógica)
int joystickY = A1;       // eixo Y do joystick (leitura analógica)
const int BOTAO_PIN = 2;  // botão (SW) do joystick -> GND quando apertado
const int BOLA_PIN  = 4;  // D0 do sensor infravermelho (LOW = detectou a bolinha)
const int SOM_PIN   = 8;  // caixa de som / buzzer

// ---------- Configurações (ajuste aqui) ----------
const bool APAGAR_RECORDE = false;          // true = apaga o recorde ao ligar (envie uma vez e volte para false)
const int  ZONA_INICIO = 80;                // quanto o joystick precisa sair do centro para iniciar o timer
const unsigned long TEMPO_PARABENS = 4000;  // tempo (ms) da tela de parabéns
const unsigned long MIN_JOGO = 3000;        // ignora detecções nos primeiros 3 segundos
const unsigned long TEMPO_SEGURAR = 1500;   // tempo (ms) segurando o botão para apagar o recorde
const unsigned long SEM_RECORDE = 0xFFFFFFFFUL;  // valor especial: "ainda não existe recorde"

// Sentido dos eixos: true inverte o movimento daquele servo
const bool INVERTER_X = true;
const bool INVERTER_Y = false;

// Zona morta do joystick (0 a 511). Dentro dela o servo fica parado no centro.
// Aumente se o servo se mexer sozinho; diminua se o joystick parecer "duro".
const int ZONA_MORTA = 40;

// Curso dos servos: 40 graus no total, centrado em 90
const int ANGULO_MIN = 70;    // limite de um lado
const int ANGULO_MAX = 110;   // limite do outro lado
const int ANGULO_CENTRO = (ANGULO_MIN + ANGULO_MAX) / 2;   // posição nivelada (90)
const int AMPLITUDE = (ANGULO_MAX - ANGULO_MIN) / 2;       // quanto gira para cada lado (20)

// ---------- Estados do jogo ----------
enum Estado { ESPERANDO, JOGANDO, PARABENS };
Estado estado = ESPERANDO;   // o jogo começa esperando o jogador

// ---------- Variáveis do jogo ----------
unsigned long recorde = SEM_RECORDE;   // melhor tempo (ms)
unsigned long inicioJogo = 0;          // instante em que a partida começou (millis)
unsigned long tempoFinal = 0;          // tempo da última partida (ms)
unsigned long inicioParabens = 0;      // instante em que a tela de parabéns apareceu
unsigned long ultimaAtualizacao = 0;   // última vez que o timer foi redesenhado no LCD

// ---------- Variáveis do botão ----------
unsigned long inicioApertoBotao = 0;   // quando o botão começou a ser segurado (0 = solto)
bool botaoJaTratado = false;           // evita apagar o recorde várias vezes no mesmo aperto

// ---------- Variáveis do joystick / servos ----------
int rawX, rawY;                // leituras brutas do joystick (0 a 1023)
int anguloX, anguloY;          // ângulos calculados para os servos
int ultimoAnguloX = -1;        // último ângulo enviado ao servo X (evita tremedeira)
int ultimoAnguloY = -1;        // último ângulo enviado ao servo Y

// ---------- Sensor da bolinha (via interrupção) ----------
// A interrupção "guarda" a passagem da bolinha mesmo se o código
// estiver ocupado escrevendo no LCD naquele instante.
volatile bool bolaDetectada = false;   // "volatile": também é alterada dentro da interrupção

// Rotina de interrupção: roda sozinha quando o nível do pino 4 muda.
// PCINT2_vect cobre os pinos 0 a 7, mas só o pino 4 está habilitado no setup().
ISR(PCINT2_vect) {
  if (digitalRead(BOLA_PIN) == LOW) {    // se o seu módulo der HIGH ao detectar, troque por HIGH
    bolaDetectada = true;                // só marca; o loop() decide o que fazer
  }
}

// ---------------------------------------------------------------------
// calcularAngulo
// Converte a leitura do joystick (0 a 1023) em um ângulo para o servo.
//  - Dentro da zona morta devolve o centro (servo parado).
//  - Fora dela, o movimento começa suave a partir do centro e vai até
//    o limite (ANGULO_MIN ou ANGULO_MAX).
//  - Se "inverter" for true, o sentido do movimento é espelhado.
// ---------------------------------------------------------------------
int calcularAngulo(int leitura, bool inverter) {
  int d = leitura - 512;   // distância do centro do joystick (-512 a +511)
  int angulo;

  if (abs(d) <= ZONA_MORTA) {
    angulo = ANGULO_CENTRO;              // joystick praticamente parado
  } else {
    // Tira a zona morta da conta, para o movimento começar suave
    if (d > 0) {
      d -= ZONA_MORTA;
    } else {
      d += ZONA_MORTA;
    }
    int maximo = 512 - ZONA_MORTA;       // maior valor possível de "d" depois do desconto
    angulo = ANGULO_CENTRO + (long)d * AMPLITUDE / maximo;   // regra de três
    angulo = constrain(angulo, ANGULO_MIN, ANGULO_MAX);      // nunca passa dos limites
  }

  if (inverter) {
    angulo = ANGULO_MIN + ANGULO_MAX - angulo;   // espelha em volta do centro
  }
  return angulo;
}

// ---------------------------------------------------------------------
// Funções do LCD
// ---------------------------------------------------------------------

// Escreve um texto na linha (0 ou 1) e apaga o resto dela, sem piscar.
void linha(uint8_t l, const char *texto) {
  char buf[17];
  snprintf(buf, sizeof(buf), "%-16s", texto);   // completa com espaços até 16 caracteres
  lcd.setCursor(0, l);
  lcd.print(buf);
}

// Converte milissegundos em texto, ex: 12345 -> "12.3s"
void tempoTexto(unsigned long ms, char *saida, size_t tam) {
  snprintf(saida, tam, "%lu.%lus", ms / 1000UL, (ms % 1000UL) / 100UL);
}

// Tela de espera: mostra o recorde.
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

// Linha de baixo durante o jogo: "Recorde: X.Xs".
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

// Linha de cima durante o jogo: "Tempo: X.Xs" (cronômetro rodando).
void mostrarTempoAtual() {
  char t[12];
  char b[17];
  tempoTexto(millis() - inicioJogo, t, sizeof(t));
  snprintf(b, sizeof(b), "Tempo: %s", t);
  linha(0, b);
}

// Tela de fim de jogo: "Parabens, seu tempo foi: X.Xs".
// (O LCD não tem acentos, por isso "Parabens".)
void mostrarParabens() {
  char t[12];
  char b[17];
  tempoTexto(tempoFinal, t, sizeof(t));
  snprintf(b, sizeof(b), "tempo foi:%6s", t);
  linha(0, "Parabens, seu");
  linha(1, b);
}

// ---------------------------------------------------------------------
// Início e fim da partida
// ---------------------------------------------------------------------

// Começa uma partida: dispara o cronômetro e desenha as telas de jogo.
void iniciarJogo() {
  estado = JOGANDO;
  inicioJogo = millis();         // guarda o instante inicial
  noInterrupts();                // protege a variável da interrupção
  bolaDetectada = false;         // descarta qualquer detecção antiga
  interrupts();
  tone(SOM_PIN, 800, 100);       // beep curto de início
  mostrarLinhaRecordeJogando();
  mostrarTempoAtual();
  ultimaAtualizacao = millis();
}

// Termina a partida: calcula o tempo, atualiza o recorde e comemora.
void finalizarJogo() {
  tempoFinal = millis() - inicioJogo;

  if (tempoFinal < recorde) {    // novo recorde (ou primeiro tempo)
    recorde = tempoFinal;
    EEPROM.put(0, recorde);      // guarda mesmo desligando a energia
  }

  estado = PARABENS;
  inicioParabens = millis();
  mostrarParabens();

  tone(SOM_PIN, 1500, 200);      // som de comemoração (duas notas)
  delay(250);
  tone(SOM_PIN, 2000, 400);
}

// ---------------------------------------------------------------------
// Reset do recorde (botão do joystick segurado)
// ---------------------------------------------------------------------
void resetarRecorde() {
  recorde = SEM_RECORDE;
  EEPROM.put(0, recorde);        // apaga também da memória permanente

  linha(0, "Recorde");
  linha(1, "apagado!");
  tone(SOM_PIN, 600, 300);
  delay(1500);

  estado = ESPERANDO;
  mostrarRecorde();
}

// ---------------------------------------------------------------------
// setup: roda uma vez ao ligar o Arduino
// ---------------------------------------------------------------------
void setup() {
  servoX.attach(6);                   // servo X no pino 6
  servoY.attach(9);                   // servo Y no pino 9
  pinMode(BOTAO_PIN, INPUT_PULLUP);   // botão com resistor interno (solto = HIGH, apertado = LOW)
  pinMode(BOLA_PIN, INPUT);
  pinMode(SOM_PIN, OUTPUT);

  // Habilita a interrupção por mudança de nível só no pino 4
  PCICR  |= (1 << PCIE2);             // liga o grupo de pinos 0 a 7
  PCMSK2 |= (1 << PCINT20);           // dentro do grupo, escolhe o pino 4

  if (APAGAR_RECORDE) {
    EEPROM.put(0, SEM_RECORDE);       // apaga o recorde se a configuração pedir
  }
  EEPROM.get(0, recorde);             // lê o recorde salvo (EEPROM vazia = 0xFFFFFFFF = sem recorde)

  // Descarta recordes impossíveis (ex: 0.5s gravado por falso alarme do sensor)
  if (recorde != SEM_RECORDE && recorde < MIN_JOGO) {
    recorde = SEM_RECORDE;
    EEPROM.put(0, recorde);
  }

  lcd.init();
  lcd.backlight();

  linha(0, "LABIRINTO");
  linha(1, "Iniciando...");
  delay(1500);

  servoX.write(ANGULO_CENTRO);        // plataforma nivelada ao ligar
  servoY.write(ANGULO_CENTRO);

  mostrarRecorde();
}

// ---------------------------------------------------------------------
// loop: roda continuamente
// ---------------------------------------------------------------------
void loop() {
  // --- 1) Joystick -> servos (funciona em todos os estados) ---
  rawX = analogRead(joystickX);
  rawY = analogRead(joystickY);

  anguloX = calcularAngulo(rawX, INVERTER_X);
  anguloY = calcularAngulo(rawY, INVERTER_Y);

  // Só manda para o servo se o ângulo mudou (evita tremedeira)
  if (anguloX != ultimoAnguloX) {
    servoX.write(anguloX);
    ultimoAnguloX = anguloX;
  }
  if (anguloY != ultimoAnguloY) {
    servoY.write(anguloY);
    ultimoAnguloY = anguloY;
  }

  // --- 2) Botão do joystick: segurar apaga o recorde (não funciona durante a partida) ---
  if (digitalRead(BOTAO_PIN) == LOW && estado != JOGANDO) {
    if (inicioApertoBotao == 0) {
      inicioApertoBotao = millis();                       // começou a segurar
    } else if (!botaoJaTratado && millis() - inicioApertoBotao >= TEMPO_SEGURAR) {
      botaoJaTratado = true;                              // só apaga uma vez por aperto
      resetarRecorde();
    }
  } else {
    inicioApertoBotao = 0;                                // soltou: reinicia a contagem
    botaoJaTratado = false;
  }

  // --- 3) Lógica do jogo (máquina de estados) ---
  switch (estado) {

    case ESPERANDO:
      // O timer começa quando o jogador mexe o joystick
      if (abs(rawX - 512) > ZONA_INICIO || abs(rawY - 512) > ZONA_INICIO) {
        iniciarJogo();
      }
      break;

    case JOGANDO:
      // A bolinha passou pelo sensor?
      if (bolaDetectada) {
        bolaDetectada = false;
        if (millis() - inicioJogo > MIN_JOGO) {   // ignora falsos alarmes logo no início
          finalizarJogo();
          break;
        }
      }
      // Atualiza o timer na tela 10 vezes por segundo (evita piscar)
      if (millis() - ultimaAtualizacao >= 100) {
        mostrarTempoAtual();
        ultimaAtualizacao = millis();
      }
      break;

    case PARABENS:
      // Depois de alguns segundos, volta a mostrar o recorde
      if (millis() - inicioParabens >= TEMPO_PARABENS) {
        estado = ESPERANDO;
        mostrarRecorde();
      }
      break;
  }

  delay(5);   // pausa curta para não perder a passagem da bolinha
}
