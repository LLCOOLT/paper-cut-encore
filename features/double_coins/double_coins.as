namespace double_coins {

// Mario gets coins from a battle.
void coins() {
    if (option::IsOn("double_coins.battles")) {
        event::SetValue(event::GetValue() * 2);
    }
}

}
