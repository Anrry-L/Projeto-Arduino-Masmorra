# Projeto-Arduino-Masmorra

Um jogo de labirinto feito com Arduino. O objetivo é levar a bolinha até o buraco no final do labirinto no menor tempo possível.

O projeto faz parte do trabalho de **reciclagem criativa de componentes do computador**: um pente de **memória RAM DDR2 de 512 MB** que iria para o lixo foi reaproveitado como uma das paredes internas do labirinto, servindo de obstáculo.

## Como jogar

1. Mexa o joystick: dois servos inclinam a base do labirinto e o cronômetro começa.
2. Guie a bolinha pelo caminho, desviando da parede de RAM.
3. Quando a bolinha chega ao fim, um sensor infravermelho detecta a chegada, o buzzer toca e o LCD mostra o seu tempo.
4. Se o tempo for o menor até agora, ele vira o novo recorde, que fica salvo mesmo desligando o Arduino.

## Componentes

| Componente | Função |
| --- | --- |
| Arduino Uno (ou Nano) | Controla tudo |
| Joystick analógico | Controla a inclinação do labirinto |
| 2 servomotores | Inclinam a base nos eixos X e Y |
| Sensor infravermelho (com saída digital D0) | Detecta a bolinha na chegada |
| Display LCD 16x2 com módulo I2C | Mostra o tempo e o recorde |
| Buzzer ou caixa de som | Toca os bipes de início e de chegada |
| Memória RAM DDR2 512 MB | Parede interna do labirinto (reciclagem) |

## Ligações

| Componente | Pino do Arduino |
| --- | --- |
| Joystick eixo X (VRx) | A0 |
| Joystick eixo Y (VRy) | A1 |
| Servo X (sinal) | 6 |
| Servo Y (sinal) | 9 |
| Sensor infravermelho (D0) | 4 |
| Buzzer | 8 |
| LCD I2C (SDA / SCL) | A4 / A5 no Uno |

O LCD usa o endereço I2C `0x27`. Se a tela não mostrar nada, o seu módulo pode usar outro endereço (por exemplo `0x3F`). Troque o valor na linha `LiquidCrystal_I2C lcd(0x27, 16, 2);`.

O código considera que o sensor manda `LOW` quando detecta a bolinha. Se o seu módulo manda `HIGH`, troque `LOW` por `HIGH` dentro da função `ISR(PCINT2_vect)`.

## Bibliotecas

- `Servo`, `Wire` e `EEPROM` já vêm com a Arduino IDE.
- `LiquidCrystal_I2C` precisa ser instalada pelo Gerenciador de Bibliotecas da Arduino IDE.

## Como enviar para o Arduino

1. Abra `labirinto/labirinto.ino` na Arduino IDE.
2. Instale a biblioteca `LiquidCrystal_I2C`.
3. Escolha a placa e a porta em **Ferramentas**.
4. Clique em **Carregar**.

A interrupção usada no sensor (`PCINT2`) é dos microcontroladores ATmega328P, como os do Uno e do Nano.

### Apagar o recorde

1. Mude `APAGAR_RECORDE` para `true` e envie o código uma vez.
2. Volte para `false` e envie de novo.

## Como o código funciona

- **Entradas:** o joystick é lido com `analogRead` (valores de 0 a 1023). O sensor infravermelho é lido com `digitalRead` dentro de uma interrupção, para a chegada da bolinha não se perder. O recorde salvo é lido da EEPROM com `EEPROM.get`.
- **Saídas:** os servos recebem o ângulo com `servoX.write` e `servoY.write`. O LCD mostra o tempo e o recorde. O buzzer toca com `tone`. O novo recorde é gravado com `EEPROM.put`.
- **Condicionais:** um `switch` controla os três estados do jogo (`ESPERANDO`, `JOGANDO` e `PARABENS`). Os `if` tratam a zona morta do joystick, só movem o servo quando o ângulo muda, ignoram alarmes falsos do sensor nos primeiros 0,5 s e salvam o recorde quando o tempo é menor.
- **Repetição:** o `loop()` repete sem parar: lê o joystick, move os servos e decide o que fazer conforme o estado. O tempo é medido com `millis()` em vez de `delay()`, para o jogo não travar.

## Equipe

Anrry, Allison, Guilherme, Ivan, João, Letícia, Max, Neto, Pinon e Yan.

Trabalho da disciplina de Introdução a Computação (ADS), orientado pela Profª Rafaella Matos.
