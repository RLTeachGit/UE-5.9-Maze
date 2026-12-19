/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

// Tests for how enemies, projectiles and pickups tell the player what they do, and how the player answers.

#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Components/SphereComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Player/MazeCharacter.h"
#include "LockAndKey/MazePickup.h"
#include "LockAndKey/MazeKey.h"
#include "Enemies/MazeEnemy.h"
#include "Enemies/MazeProjectile.h"
#include "Enemies/MazeEnemyStatusWidget.h"
#include "Components/StaticMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Tests/MazeCombatTestTypes.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	const EAutomationTestFlags CombatTestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	struct FCombatWorld
	{
		UWorld* World = nullptr;
		UMazeCombatListener* Listener = nullptr;

		FCombatWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
			Context.SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			// Touching is only noticed once the game has begun.
			World->GetWorldSettings()->NotifyBeginPlay();
			Listener = NewObject<UMazeCombatListener>(World);
		}
		~FCombatWorld()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}

		template <typename T>
		T* Make(const FVector& At = FVector::ZeroVector)
		{
			FActorSpawnParameters Parameters;
			Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			return World->SpawnActor<T>(T::StaticClass(), At, FRotator::ZeroRotator, Parameters);
		}
	};
}

// ---------------------------------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMazeCombatPlayerTest, "Maze.Combat.Player", CombatTestFlags)
bool FMazeCombatPlayerTest::RunTest(const FString&)
{
	FCombatWorld T;

	// The plain player: nothing overridden.
	AMazeCharacter* Plain = T.Make<AMazeCharacter>();
	Plain->bPrintMessages = false;
	Plain->OnHealthChanged.AddDynamic(T.Listener, &UMazeCombatListener::Health);
	Plain->OnDied.AddDynamic(T.Listener, &UMazeCombatListener::Died);
	Plain->OnCollected.AddDynamic(T.Listener, &UMazeCombatListener::Collected);
	TestEqual(TEXT("Health starts at 100"), Plain->Health, 100.f);
	TestEqual(TEXT("10 points of damage take 1 of health"), Plain->TakeHit(nullptr, 250.f, TEXT("Bite")), 25.f);
	TestEqual(TEXT("and the health is lower"), Plain->Health, 75.f);
	TestEqual(TEXT("A health bar can read it as a fraction"), Plain->GetHealthFraction(), 0.75f);
	TestEqual(TEXT("which is announced"), T.Listener->TakeHeard(), FString(TEXT("health:75:-25")));

	Plain->Defence = 100.f;
	TestEqual(TEXT("Defence comes off the damage first"), Plain->TakeHit(nullptr, 250.f, TEXT("Bite")), 15.f);
	Plain->Defence = 1000.f;
	TestEqual(TEXT("Defence can block all of it"), Plain->TakeHit(nullptr, 250.f, TEXT("Bite")), 0.f);
	TestEqual(TEXT("and then nothing changes"), Plain->Health, 60.f);
	Plain->Defence = 0.f;
	T.Listener->TakeHeard();

	Plain->DamagePerHealthPoint = 50.f;
	TestEqual(TEXT("The scale is a setting on the player"), Plain->TakeHit(nullptr, 250.f, TEXT("Bite")), 5.f);
	Plain->DamagePerHealthPoint = 10.f;
	TestEqual(TEXT("Damage above 1000 counts as 1000, and no more is lost than there is"), Plain->TakeHit(nullptr, 5000.f, TEXT("Crush")), 55.f);
	TestTrue(TEXT("At 0 the player has died"), Plain->IsDead() && Plain->Health == 0.f);
	TestTrue(TEXT("which is announced once"), T.Listener->TakeHeard().EndsWith(TEXT("health:0:-55 died")));
	TestEqual(TEXT("The dead take no more hits"), Plain->TakeHit(nullptr, 100.f, TEXT("Bite")), 0.f);
	TestEqual(TEXT("and cannot be healed"), Plain->Heal(10.f), 0.f);
	TestEqual(TEXT("so nothing more is heard"), T.Listener->TakeHeard(), FString());
	TestTrue(TEXT("Is Dead can be read"), Plain->bIsDead);

	// Dead means no walking, but looking is left alone.
	TestFalse(TEXT("A dead player cannot move"), Plain->CanMove());
	Plain->Walk(FVector::ForwardVector, 1.f);
	TestTrue(TEXT("so walking does nothing"), Plain->ConsumeMovementInputVector().IsNearlyZero());
	Plain->OnRevived.AddDynamic(T.Listener, &UMazeCombatListener::Revived);
	Plain->Revive(40.f);
	TestTrue(TEXT("Revive brings the player back"), !Plain->IsDead() && !Plain->bIsDead && Plain->Health == 40.f);
	TestEqual(TEXT("which is announced"), T.Listener->TakeHeard(), FString(TEXT("health:40:40 revived")));
	TestTrue(TEXT("A living player can move"), Plain->CanMove());
	Plain->Walk(FVector::ForwardVector, 1.f);
	TestTrue(TEXT("so walking works again"), Plain->ConsumeMovementInputVector().Equals(FVector::ForwardVector));
	Plain->SetHealth(0.f);
	TestTrue(TEXT("Setting Health to 0 kills as well"), Plain->IsDead());
	TestEqual(TEXT("and says so"), T.Listener->TakeHeard(), FString(TEXT("health:0:-40 died")));
	Plain->SetHealth(50.f);
	TestTrue(TEXT("Set Health does not bring the dead back"), Plain->IsDead() && Plain->Health == 0.f);
	Plain->Revive();
	TestTrue(TEXT("Revive with no number gives back the health the game started with"), !Plain->IsDead() && Plain->Health == 100.f);
	Plain->SetHealth(40.f);
	T.Listener->TakeHeard();

	// The rule for moving can be changed, as a Blueprint child would.
	AMazeTestPlayer* Ghost = T.Make<AMazeTestPlayer>(FVector(0, 0, 9000));
	Ghost->bMoveWhenDead = true;
	Ghost->SetHealth(0.f);
	TestTrue(TEXT("A player that overrides Can Move may walk when dead"), Ghost->IsDead() && Ghost->CanMove());
	Ghost->Walk(FVector::RightVector, 1.f);
	TestTrue(TEXT("and does"), Ghost->ConsumeMovementInputVector().Equals(FVector::RightVector));
	Ghost->Destroy();

	// Healing.
	TestEqual(TEXT("Heal gives health back"), Plain->Heal(30.f), 30.f);
	TestEqual(TEXT("and health may go above 100"), Plain->Heal(100.f), 100.f);
	TestEqual(TEXT("to here"), Plain->Health, 170.f);
	Plain->MaxHealth = 200.f;
	TestEqual(TEXT("unless Max Health says where to stop"), Plain->Heal(100.f), 30.f);
	TestEqual(TEXT("A negative amount does nothing"), Plain->Heal(-5.f), 0.f);

	// A pickup tells the player about itself.
	T.Listener->TakeHeard();
	AMazePickup* Coin = T.Make<AMazePickup>();
	TestEqual(TEXT("A pickup with no name uses its class name"), Coin->GetPickupName(), FString(TEXT("MazePickup")));
	Coin->PickupName = TEXT("Coin");
	TestEqual(TEXT("or the name it is given"), Coin->GetPickupName(), FString(TEXT("Coin")));
	TestTrue(TEXT("The pickup is collected"), Coin->PickUp(Plain));
	TestEqual(TEXT("and the player was told"), T.Listener->TakeHeard(), FString(TEXT("collected")));

	// A player that overrides the events, as a Blueprint child would.
	AMazeTestPlayer* Hero = T.Make<AMazeTestPlayer>();
	AMazePickup* Gem = T.Make<AMazePickup>();
	Gem->PickupName = TEXT("Gem");
	Gem->Value = 50;
	Gem->SpecialPower = TEXT("Double jump");
	Gem->PickUp(Hero);
	TestEqual(TEXT("The player's own Collect gets the pickup's fields"), Hero->TakeTold(), FString(TEXT("collect:Gem:50:Double jump")));

	AMazeKey* Key = T.Make<AMazeKey>();
	Key->PickUp(Hero);
	TestTrue(TEXT("A key is a pickup too, so the player is told about it the same way"), Hero->TakeTold().StartsWith(TEXT("collect:MazeKey")));

	// A pickup that decides for itself what it does.
	Hero->Health = 50.f;
	AMazeTestPotion* Potion = T.Make<AMazeTestPotion>();
	Potion->Value = 20;
	Potion->PickUp(Hero);
	TestEqual(TEXT("A potion heals instead of being collected"), Hero->TakeTold(), FString(TEXT("healed:20")));
	TestEqual(TEXT("and the health went up"), Hero->Health, 70.f);

	// Something that is not a Maze Character can still pick things up.
	AActor* Other = T.Make<AActor>();
	TestTrue(TEXT("Anything can pick up a pickup"), T.Make<AMazePickup>()->PickUp(Other));
	return true;
}

// ---------------------------------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMazeCombatEnemyTest, "Maze.Combat.Enemy", CombatTestFlags)
bool FMazeCombatEnemyTest::RunTest(const FString&)
{
	FCombatWorld T;
	AMazeTestPlayer* Hero = T.Make<AMazeTestPlayer>(FVector(0, 0, 200));
	APlayerController* Controller = T.World->SpawnActor<APlayerController>();
	Controller->Possess(Hero);
	TestTrue(TEXT("The player is controlled by a player"), Hero->GetController() == Controller);

	AMazeEnemy* Rat = T.Make<AMazeEnemy>(FVector(2000, 0, 200));
	Rat->OnAttacked.AddDynamic(T.Listener, &UMazeCombatListener::Attacked);
	TestTrue(TEXT("An enemy is a Character"), Rat->IsA<ACharacter>());
	TestNull(TEXT("Far apart, nothing is touched"), Rat->GetTouchedTarget());

	// The enemy tells the player what it inflicts.
	Rat->AttackPower = 300.f;
	Rat->AttackDescription = TEXT("Bite");
	TestEqual(TEXT("Attack returns the health lost"), Rat->Attack(Hero), 30.f);
	TestEqual(TEXT("The player was told the enemy's own numbers"), Hero->TakeTold(), FString(TEXT("hit:Bite:300:0:30")));
	TestEqual(TEXT("and the enemy announces the attack"), T.Listener->TakeHeard(), FString(TEXT("attacked:30")));

	// A different enemy needs nothing new from the player.
	AMazeEnemy* Ogre = T.Make<AMazeEnemy>(FVector(-2000, 0, 200));
	Ogre->AttackPower = 800.f;
	Ogre->AttackDescription = TEXT("Club");
	Hero->Shield = 500.f;
	TestEqual(TEXT("The player's own Defend is asked"), Ogre->Attack(Hero), 30.f);
	TestEqual(TEXT("and what it blocked is reported"), Hero->TakeTold(), FString(TEXT("hit:Club:800:500:30")));
	TestEqual(TEXT("Attacking nobody does nothing"), Ogre->Attack(nullptr), 0.f);
	Hero->Shield = 0.f;

	// Timers only move once per frame, and a new timer starts counting on the frame after it was set.
	const auto PassTime = [&T](float Seconds)
	{
		++GFrameCounter;
		T.World->GetTimerManager().Tick(0.f);
		++GFrameCounter;
		T.World->GetTimerManager().Tick(Seconds);
	};

	// Touching.
	Hero->Health = 100.f;
	Rat->AttackCooldown = 0.5f;
	Rat->SetActorLocation(Hero->GetActorLocation() + FVector(90, 0, 0));
	TestTrue(TEXT("Moved next to the player, it is touching"), Rat->GetTouchedTarget() == Hero);
	TestEqual(TEXT("and it attacked by itself"), Hero->TakeTold(), FString(TEXT("hit:Bite:300:0:30")));
	Rat->SetActorLocation(Hero->GetActorLocation() + FVector(95, 0, 0));
	TestEqual(TEXT("but not again before the cooldown"), Hero->TakeTold(), FString());
	PassTime(0.6f);
	TestEqual(TEXT("After the cooldown it attacks again while still touching"), Hero->TakeTold(), FString(TEXT("hit:Bite:300:0:30")));
	Rat->SetActorLocation(FVector(2000, 0, 200));
	PassTime(0.6f);
	TestEqual(TEXT("Moved away, it stops"), Hero->TakeTold(), FString());

	Rat->bAttackOnTouch = false;
	Rat->SetActorLocation(Hero->GetActorLocation() + FVector(90, 0, 0));
	TestEqual(TEXT("With Attack On Touch off, touching does nothing"), Hero->TakeTold(), FString());
	Rat->SetActorLocation(FVector(2000, 0, 200));
	Rat->bAttackOnTouch = true;

	// Only players, unless told otherwise.
	AMazeTestPlayer* Bystander = T.Make<AMazeTestPlayer>(FVector(0, 3000, 200));
	Rat->SetActorLocation(Bystander->GetActorLocation() + FVector(90, 0, 0));
	TestTrue(TEXT("A character no player controls is left alone"), Rat->GetTouchedTarget() == nullptr && Bystander->TakeTold().IsEmpty());
	Rat->bOnlyAttackPlayers = false;
	TestTrue(TEXT("unless Only Attack Players is off"), Rat->GetTouchedTarget() == Bystander);
	Rat->bOnlyAttackPlayers = true;
	Rat->SetActorLocation(FVector(2000, 0, 200));

	// Projectiles.
	TestTrue(TEXT("An enemy has a projectile to fire"), Rat->ProjectileClass == AMazeProjectile::StaticClass());
	T.Listener->TakeHeard();
	AMazeProjectile* Missile = Rat->Fire(Hero);
	TestNotNull(TEXT("Fire makes a projectile"), Missile);
	if (Missile)
	{
		Missile->OnHitCharacter.AddDynamic(T.Listener, &UMazeCombatListener::Landed);
		const FVector Aim = (Hero->GetActorLocation() - Rat->GetActorLocation()).GetSafeNormal2D();
		TestTrue(TEXT("It starts just in front of the enemy"), FVector::Dist2D(Missile->GetActorLocation(), Rat->GetActorLocation()) < 100.0);
		TestTrue(TEXT("pointing at the target"), FVector::DotProduct(Missile->GetActorForwardVector().GetSafeNormal2D(), Aim) > 0.99);
		TestTrue(TEXT("and belongs to the enemy"), Missile->GetOwner() == Rat && Missile->GetInstigator() == Rat);
		const UProjectileMovementComponent* Movement = Missile->FindComponentByClass<UProjectileMovementComponent>();
		TestTrue(TEXT("It flies straight, without falling"), Movement && Movement->ProjectileGravityScale == 0.f);

		Missile->Damage = 400.f;
		Missile->Description = TEXT("Fireball");
		Hero->Health = 100.f;
		Missile->SetActorLocation(Hero->GetActorLocation());
		TestEqual(TEXT("Reaching the player, it tells the player its own numbers"), Hero->TakeTold(), FString(TEXT("hit:Fireball:400:0:40")));
		TestEqual(TEXT("and says it landed"), T.Listener->TakeHeard(), FString(TEXT("landed")));
		TestTrue(TEXT("then it is gone"), !IsValid(Missile) || Missile->IsActorBeingDestroyed());
	}

	// A projectile never hits whoever fired it, nor a character no player controls.
	AMazeProjectile* Stray = Rat->Fire(nullptr);
	if (Stray)
	{
		TestTrue(TEXT("With no target it goes straight ahead"), FVector::DotProduct(Stray->GetActorForwardVector(), Rat->GetActorForwardVector()) > 0.99);
		Stray->SetActorLocation(Bystander->GetActorLocation());
		TestTrue(TEXT("It passes a character no player controls"), IsValid(Stray) && Bystander->TakeTold().IsEmpty());
		Stray->bOnlyHitPlayers = false;
		Stray->SetActorLocation(FVector(0, 0, 5000));
		Stray->SetActorLocation(Bystander->GetActorLocation());
		TestEqual(TEXT("unless Only Hit Players is off"), Bystander->TakeTold(), FString(TEXT("hit:Missile:100:0:10")));
	}
	Rat->ProjectileClass = nullptr;
	TestNull(TEXT("With no Projectile Class, Fire makes nothing"), Rat->Fire(Hero));

	// An enemy can be hit too, and looks after its own health.
	AMazeEnemy* Bat = T.Make<AMazeEnemy>(FVector(0, -3000, 200));
	Bat->bPrintMessages = false;
	Bat->OnHealthChanged.AddDynamic(T.Listener, &UMazeCombatListener::EnemyHealth);
	Bat->OnDied.AddDynamic(T.Listener, &UMazeCombatListener::EnemyDied);
	T.Listener->TakeHeard();
	TestEqual(TEXT("An enemy with no name uses its class name"), Bat->GetEnemyName(), FString(TEXT("MazeEnemy")));
	Bat->EnemyName = TEXT("Bat");
	TestEqual(TEXT("or the name it is given"), Bat->GetEnemyName(), FString(TEXT("Bat")));
	TestTrue(TEXT("It starts with full health"), Bat->Health == 100.f && Bat->GetHealthFraction() == 1.f);
	TestEqual(TEXT("A hit takes health the same way as the player's"), Bat->TakeHit(Hero, 400.f, TEXT("Sword")), 40.f);
	TestEqual(TEXT("The bar shows what is left"), Bat->GetHealthFraction(), 0.6f);
	Bat->Defence = 300.f;
	TestEqual(TEXT("Its Defence blocks part of a hit"), Bat->TakeHit(Hero, 400.f, TEXT("Sword")), 10.f);
	Bat->Defence = 0.f;
	TestEqual(TEXT("Heal gives health back"), Bat->Heal(20.f), 20.f);
	TestEqual(TEXT("but never above Max Health"), Bat->Heal(500.f), 30.f);
	TestEqual(TEXT("Each change is announced"), T.Listener->TakeHeard(), FString(TEXT("enemyhealth:60:-40 enemyhealth:50:-10 enemyhealth:70:20 enemyhealth:100:30")));
	Bat->bDestroyWhenDead = false;
	TestEqual(TEXT("A hit takes no more than there is"), Bat->TakeHit(Hero, 1000.f, TEXT("Sword")), 100.f);
	TestTrue(TEXT("At 0 it has died"), Bat->IsDead() && Bat->GetHealthFraction() == 0.f);
	TestEqual(TEXT("which is announced"), T.Listener->TakeHeard(), FString(TEXT("enemyhealth:0:-100 enemydied")));
	TestTrue(TEXT("With Destroy When Dead off it stays"), IsValid(Bat) && !Bat->IsActorBeingDestroyed());
	TestEqual(TEXT("A dead enemy takes no more hits"), Bat->TakeHit(Hero, 100.f, TEXT("Sword")), 0.f);
	TestEqual(TEXT("cannot attack"), Bat->Attack(Hero), 0.f);
	TestNull(TEXT("and cannot fire"), Bat->Fire(Hero));
	AMazeEnemy* Moth = T.Make<AMazeEnemy>(FVector(0, -4000, 200));
	Moth->bPrintMessages = false;
	Moth->TakeHit(Hero, 1000.f, TEXT("Sword"));
	TestTrue(TEXT("Usually a dead enemy is removed"), !IsValid(Moth) || Moth->IsActorBeingDestroyed());

	// What it looks like.
	TArray<UStaticMeshComponent*> Parts;
	Rat->GetComponents(Parts);
	TestEqual(TEXT("The plain body is a cylinder and two balls"), Parts.Num(), 3);
	bool bRed = Parts.Num() == 3;
	for (const UStaticMeshComponent* Part : Parts)
	{
		FLinearColor Colour = FLinearColor::Black;
		const UMaterialInstanceDynamic* Paint = Cast<UMaterialInstanceDynamic>(Part->GetMaterial(0));
		bRed &= Part->IsVisible() && Part->GetStaticMesh() && Paint && Paint->GetVectorParameterValue(FName(TEXT("Color")), Colour) && Colour.Equals(Rat->BodyColor);
	}
	TestTrue(TEXT("and it is red"), bRed && Rat->BodyColor.R > 0.8f && Rat->BodyColor.G < 0.1f);
	Rat->bShowDefaultBody = false;
	Rat->RefreshLook();
	TestTrue(TEXT("It can be hidden once the enemy has a mesh of its own"), Parts.Num() == 3 && !Parts[0]->IsVisible());
	const UWidgetComponent* Sign = Rat->FindComponentByClass<UWidgetComponent>();
	TestTrue(TEXT("A sign for the name and health bar floats above it"), Sign && Sign->GetRelativeLocation().Z > 88.0 && Sign->GetWidgetClass() == UMazeEnemyStatusWidget::StaticClass());
	UMazeEnemyStatusWidget* Bar = NewObject<UMazeEnemyStatusWidget>(T.World);
	Bar->Fraction = 1.f;
	TestTrue(TEXT("The bar is one colour when full"), Bar->GetBarColor().Equals(Bar->FullColor));
	Bar->Fraction = 0.f;
	TestTrue(TEXT("and another when empty"), Bar->GetBarColor().Equals(Bar->EmptyColor));

	// The dead are left alone.
	Hero->TakeHit(nullptr, 1000.f, TEXT("End"));
	Hero->TakeHit(nullptr, 1000.f, TEXT("End"));
	TestTrue(TEXT("The player died"), Hero->IsDead() && Hero->TakeTold().EndsWith(TEXT("died")));
	Rat->SetActorLocation(Hero->GetActorLocation() + FVector(90, 0, 0));
	TestTrue(TEXT("A dead player is not attacked"), Rat->GetTouchedTarget() == nullptr && Hero->TakeTold().IsEmpty());
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
